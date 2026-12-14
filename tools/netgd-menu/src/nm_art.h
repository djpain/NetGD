/* Box art (design step 11): the picture at the right of the list for the game under the cursor, after the cursor has stood
   still for 300 ms.  In this order:
   1. NETGD.ART in the game's folder (the user's own picture):
        0  4  "NGAR"    4  2  version = 1    6  2  width = 128    8  2  height = 128    10  6  reserved (ignored)
        16 32768  128 x 128 pixels, rows from the top, RGB565, little endian
      read 4 KiB per UI frame.  Pillow-free PC side: tools/netgd-send/netgd_send/art.py.
   2. else 0GDTEX.PVR in the ISO9660 root of the game's image, as GDmenu shows it (nm_gdtex.h: GDI, CDI, CUE/BIN; nm_pvr.h:
      the texture formats), NM_GT_UNITS card sector reads (8 KiB) per UI frame.  A NETGD.ART that is there but not usable
      (another size or version, short) falls through to this; a card error does not.
   3. else nothing: the view draws its generated tile.
   Read on the light mount (read-only FatFs).  Whatever is missing, malformed or unreadable is simply not shown: the list
   never waits for it and never reports an error.  A cursor move, a launch, the network screen or an unmount cancels the
   work at once (nm_art_select / nm_art_cancel close the file).  Nothing here has run on a Dreamcast.

   RAM: px 32 KiB (as before), nm_gt_t about 3.6 KiB (the 2 KiB VQ codebook in it), a FIL checkpoint (sizeof(FIL), about
   560 bytes), and in nm_gdtex.c 4 KiB of sheet text / CDI window and a 2352-byte sector: about 10.7 KiB more than before. */
#ifndef NM_ART_H
#define NM_ART_H
#include <stdint.h>
#include "nm.h"
#include "ff.h"
#include "nm_gdtex.h"

#define NM_ART_PW         128
#define NM_ART_PH         128
#define NM_ART_HDR       16
#define NM_ART_BYTES     (NM_ART_PW * NM_ART_PH * 2)
#define NM_ART_DEBOUNCE_MS 300
#define NM_ART_CHUNK     4096

/* where the picture goes: a block of the text grid that the core keeps blank while a picture is shown (12 x 24 px cells) */
#define NM_ART_COL       42
#define NM_ART_ROW       2
#define NM_ART_COLS      (NM_COLS - NM_ART_COL)     /* 11 cells = 132 px for 128 */
#define NM_ART_ROWS      6                          /* 144 px for 128 */

/* NM_ART_DISC: reading the image's 0GDTEX.PVR (after NETGD.ART was not there or not usable) */
enum { NM_ART_NONE = 0, NM_ART_WAIT, NM_ART_LOADING, NM_ART_READY, NM_ART_FAILED, NM_ART_DISC };
enum { NM_ART_SRC_NONE = 0, NM_ART_SRC_FILE, NM_ART_SRC_DISC };    /* where the shown picture came from */

/* a big file's seek is walked one cluster at a time; a copy of the FIL this far before a far target is kept, so that a
   later read a little before the target (a CDI's descriptor before its trailer) does not walk the chain from its start */
#define NM_ART_CP_LAG    (1024u * 1024u)

typedef struct {
    int state;
    char folder[NM_FOLDER_MAX + 1];     /* the folder the state is about ("" = none) */
    uint32_t since;                     /* when the folder was chosen (ms) */
    int open;                           /* `f` is open */
    uint32_t got;                       /* pixel bytes read so far */
    int src;                            /* NM_ART_SRC_* of the picture in px */
    FIL f;
    FIL cp;                             /* the checkpoint (a copy of `f` at cp.fptr), valid when cp_ok */
    int cp_ok;
    uint32_t cp_goal;                   /* the cluster-aligned offset where the walk under way saves it (0 = none) */
    nm_gt_t gt;
    uint16_t px[NM_ART_PW * NM_ART_PH];
} nm_art_t;

void nm_art_init(nm_art_t *a);
/* The cursor is on `folder` (NULL = on nothing).  A folder different from the current one drops the current picture and
   starts the 300 ms wait; the same folder changes nothing. */
void nm_art_select(nm_art_t *a, const char *folder, uint32_t now);
/* Close the file and forget the folder (before the volume is unmounted or a launch starts). */
void nm_art_cancel(nm_art_t *a);
/* One frame of work (the debounce, then at most one 4 KiB read of NETGD.ART, or NM_GT_UNITS sectors of the image).  Needs
   the light mount. */
void nm_art_step(nm_art_t *a, uint32_t now);
/* The first NM_GT_IP bytes of the IP.BIN of `folder`'s image (the image the firmware takes, nm_gdtex.h nm_gt_begin_ip), read
   at once on the light mount: for the region check before a launch (nm_region.h).  Cancels any picture work first and leaves
   the art idle (no file open).  *gd (may be NULL): 1 when the image is a GD-ROM's (a .gdi, or a .cue with REM HIGH-DENSITY
   AREA), 0 for a CD's (.cdi, other .cue).  0 = read, -1 = no IP.BIN found (no image, an image this does not read, a malformed
   one), -2 = the card failed.  Bounded: a few sheet / descriptor reads and one sector. */
int nm_art_read_ip(nm_art_t *a, const char *folder, uint8_t *ip, int *gd);
/* the finished picture, or NULL */
const uint16_t *nm_art_pixels(const nm_art_t *a);

/* 0 when these 16 bytes are the header of a picture the menu shows; -1 otherwise (the reserved bytes are not looked at) */
int nm_art_check_header(const uint8_t *h);

#endif
