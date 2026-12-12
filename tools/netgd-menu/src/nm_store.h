/* The menu's settings on the SD card (DC TOOLBOX plan stage 1, LOG R277): /NETGD/MENU.DAT.

   The file: 8 KiB, ONE contiguous extent, two 4 KiB slots (offset 0 and 4096).  A slot:
       0  "NGMS"
       4  u16 version (NM_SET_VERSION = 1; a higher one: written by a newer menu, never overwritten)
       6  u16 header bytes (20)
       8  u32 seq        the slot with the highest seq (serial compare) of the valid ones is the current one
      12  u32 length     payload bytes from offset 20 (at most 4096 - 20)
      16  u32 CRC-32     (zlib) of bytes 0..15 and then the payload
      20  payload, version 1:
            u8 sort mode, u8 language (0 auto, 1 Japanese, 2 English), u16 favourites
            last_folder NUL, last disc folder NUL, favourite NUL x favourites   (folder NAMES, never an index or position)
            anything after that: fields of a later stage, kept as they are when this menu writes the slot again
       the rest of the slot: zero
   All little endian.  A reader takes the slot with the highest seq whose header, CRC and strings are valid; none: defaults.

   Writing (only a NetGD firmware with FW_CAP_SDW, inside its armed SD session, nm_sd.h):
     - normal save: no FAT or directory change.  The OLDER slot's 8 sectors are written in place through the file's extent
       (the one place the menu lifts ngblk_readonly), then read back and compared, and the firmware's VERIFY (E0 12) CRC
       of them must match too.  A power cut leaves the other slot - the previous value - valid.
     - first creation (once): ngfs_light_create (MENU.TMP, contiguous, then renamed to MENU.DAT in one sector write).
       If it cannot be done, the settings are just not saved.
   A MENU.DAT that is there but not usable (the wrong size, not one run, read-only, contents neither ours nor zero) is
   never written and never deleted (review of R277: an unlink of a damaged entry could free another file's clusters, and a
   later, larger format must survive): the settings are just not kept.
   Older firmware, a firmware without FW_CAP_SDW: read only (the settings live in RAM; the Information screen says so).
   A failure never stops anything: the menu goes on (a launch goes on) without the save. */
#ifndef NM_STORE_H
#define NM_STORE_H
#include <stdint.h>
#include "nm.h"

#define NM_SET_PATH    "0:/NETGD/MENU.DAT"
#define NM_SET_TMP     "0:/NETGD/MENU.TMP"
#define NM_SET_SIZE    8192u
#define NM_SET_SLOT    4096u
#define NM_SET_HDR     20u
#define NM_SET_VERSION 1u
#define NM_SET_FAV_MAX 128
/* the contiguous search of the first creation reads at most this many FAT sectors (each twice): about 0.6 s on the console */
#define NM_SET_FIND_BUDGET 512u

enum { NM_SORT_NUMBER = 0, NM_SORT_NAME = 1, NM_SORT_COUNT };   /* the list order (nm_order.h, R278) */

typedef struct {
    uint8_t sort;                               /* NM_SORT_* */
    uint8_t lang;                               /* NM_LANG_* (nm_ui.h): 0 auto, 1 Japanese, 2 English */
    char last_folder[NM_FOLDER_MAX + 1];        /* the folder of the last game started from the list ("" = none) */
    char last_disc[NM_FOLDER_MAX + 1];          /* a later stage: the last disc of a multi-disc game */
    int nfav;
    char fav[NM_SET_FAV_MAX][NM_FOLDER_MAX + 1];
    uint16_t extra_len;                         /* payload bytes after the known fields (a later stage's), kept */
    uint8_t extra[NM_SET_SLOT - NM_SET_HDR];
} nm_settings_t;

/* ---- the format (pure; host tests) ---- */
void nm_settings_defaults(nm_settings_t *s);
/* the slot bytes for `s` with this seq; 0 ok, -1 does not fit in a slot */
int nm_settings_encode(const nm_settings_t *s, uint32_t seq, uint8_t slot[NM_SET_SLOT]);
/* NM_SLOT_OK (*s, *seq set), NM_SLOT_BAD, or NM_SLOT_NEWER (a valid header and CRC of a later version: *seq set) */
enum { NM_SLOT_BAD = 0, NM_SLOT_OK = 1, NM_SLOT_NEWER = 2 };
int nm_settings_decode(const uint8_t slot[NM_SET_SLOT], nm_settings_t *s, uint32_t *seq);
/* the current slot of a whole file: its index (0 / 1) with *s and *seq, or -1 (none valid: *s = defaults).  *newer: a slot of
   a later version holds the highest seq (the file must not be written). */
/* 1 when s encodes into one slot (the favourites leave room) */
int nm_settings_fits(const nm_settings_t *s);
int nm_settings_pick(const uint8_t file[NM_SET_SIZE], nm_settings_t *s, uint32_t *seq, int *newer);

/* ---- the store ---- */
enum {
    NM_STORE_NONE = 0,                          /* no card read (no NetGD, no SD): RAM only */
    NM_STORE_RAM,                               /* the firmware cannot write the card (no FW_CAP_SDW): RAM only */
    NM_STORE_READY,                             /* the file is there, one extent: saves go to it */
    NM_STORE_NEW,                               /* no usable file: the first save makes it */
    NM_STORE_FAILED,                            /* a read error, or a save failed: no more writes until the next start */
    NM_STORE_NEWER,                             /* made by a newer menu: read, never overwritten */
    NM_STORE_BAD                                /* a MENU.DAT that is not ours to write (wrong size, not one run of clusters,
                                                   read-only, neither slot "NGMS" nor all zero): never written or deleted */
};

typedef struct {
    nm_settings_t cur;                          /* the settings in use (RAM) */
    int mode;                                   /* NM_STORE_* */
    uint32_t lba;                               /* READY: the file's first sector */
    int slot;                                   /* READY: the slot holding the card's value (-1: neither is valid) */
    uint32_t seq;                               /* its seq */
    uint8_t saved[NM_SET_SLOT];                 /* the payload on the card (to skip a save that changes nothing) */
    uint32_t saved_len;
    int have_saved;
    uint32_t saves, writes, fails, creates;     /* save calls that wrote / sector writes of the store / failures / creations */
    uint32_t verify_calls;
    char why[48];                               /* the last failure, for the logs and the tests */
} nm_store_t;

void nm_store_init(nm_store_t *st);
/* Read the file (the card mounted light, nm_sd open).  can_write: the firmware has FW_CAP_SDW (nm_sd mode ARM).
   keep_cur: the settings in RAM stay (after the transfer screen: only the file's place is looked up again). */
void nm_store_load(nm_store_t *st, int can_write, int keep_cur);
/* Write st->cur if it differs from the card's value (while mounted light and armed).  0 saved or nothing to save,
   1 not written (RAM only / failed earlier / newer file), -1 the write failed now (mode becomes FAILED).  Bounded: one
   8-sector write, its read-back and one VERIFY (creation: ngfs_light_create's budget). */
int nm_store_save(nm_store_t *st);
/* the Information screen's "Settings" value (English; nm_view translates) */
const char *nm_store_status(const nm_store_t *st);

#endif
