/* The disc picture of a game: 0GDTEX.PVR in the root of the ISO9660 file system of its image (what GDmenu shows), read a
   few sectors per UI frame and decoded into the 128 x 128 panel picture (nm_pvr.h).  nm_art.c runs it when the folder has
   no usable NETGD.ART.

   Images, chosen as the firmware chooses them (.gdi, else .cdi, else .cue; nm_scan.c):
     GDI  the text (<= 4 KiB read) lists the tracks; the file system starts on the first data track at LBA >= 45000
          (track 3); every data track is mapped (its file from its LBA, up to the next track's LBA), 2048 or 2352-byte
          sectors (raw: the mode byte says where the 2048 bytes are).
     CDI  DiscJuggler v2, v3, v3.5 (as cdirip reads them; the arithmetic of the LBAs and file offsets is
          common/discimg cdi.rs).  The file system starts on the first data track of the last session; that session's
          data tracks are mapped.  2048, 2336 and 2352-byte sectors.  Only the picture file is read: it is a plain data
          file (the scrambling of a self-boot 1ST_READ.BIN does not touch it).
     CUE  the LBAs as common/discimg cue.rs (Redump GD-ROM sheets: the high-density area from 45000, one file per track;
          a CD's sheet from 0).  MODE1/2048, MODE1/2352, MODE2/2352, MODE2/2336 and AUDIO tracks in BINARY files.  The
          sizes of the files before a track are learnt by opening them, one per step, only when a lookup needs them.
     The menu lists no other image type (CCD, MDS and ISO are converted on the PC, R248).
   ISO9660: the PVD at fs + 16, the root directory (<= 32 sectors), "0GDTEX.PVR" (any case, any ";n").  Extents are disc
   LBAs; a file system written from LBA 0 into a later track (its root below fs + 17) is read relative to fs.

   Work is counted in units of one 512-byte card sector read: a step stops when its units are spent (a read starts only when
   its sectors fit, or on a fresh step), so a step reads about `units` sectors and never much more.  A lone sector (a FAT
   sector, the partial sector at either end of a read) counts 2: ngblk reads it twice.  Every offset, size and
   count from the card is untrusted and checked; anything unknown, malformed or truncated ends with NM_GT_NOPIC.
   Nothing here has run on a Dreamcast. */
#ifndef NM_GDTEX_H
#define NM_GDTEX_H
#include <stddef.h>
#include <stdint.h>
#include "nm_pvr.h"

#define NM_GT_UNITS     16          /* card sector reads (512 bytes) per UI frame: 8 KiB (a one-sector read counts twice:
                                       ngblk reads a lone sector twice and compares, the G1 bit-flip guard) */
#define NM_GT_TEXT      4096        /* the GDI / CUE text kept, the CDI descriptor window */
#define NM_GT_NAME      256
#define NM_GT_TRK       8           /* CDI: data tracks of the last session kept */
#define NM_GT_FILES     100         /* CUE: files whose sizes can be learnt */
#define NM_GT_ROOT_SECS 32
#define NM_GT_IP        256         /* nm_gt_begin_ip: the IP.BIN bytes kept (the header: area symbols, product, boot file) */
#define NM_GT_OPEN_COST 4           /* units charged for an f_open (a directory sector or two, each read twice) */

enum { NM_GT_IMG_NONE = 0, NM_GT_IMG_GDI, NM_GT_IMG_CDI, NM_GT_IMG_CUE };
enum { NM_GT_MORE = 0, NM_GT_DONE = 1, NM_GT_NOPIC = -1, NM_GT_CARD = -2 };

/* The game folder's files (nm_art.c: read-only FatFs on the light mount; the tests: memory) */
typedef struct {
    void *ctx;
    /* the folder's image as the firmware takes it: NM_GT_IMG_*, its name to `name`; -2 = card error */
    int (*image)(void *ctx, char *name, size_t n);
    /* open a file of the folder (closing the one open): 0 ok + its size, -1 not there, -2 card error */
    int (*open)(void *ctx, const char *name, uint32_t *size);
    /* go to byte `off` of the open file (off <= size), spending *units: 1 = there, 0 = not yet (call again), -2 card error */
    int (*seek)(void *ctx, uint32_t off, int *units);
    /* `n` bytes from there (the caller has checked they are in the file), charging *units what the card really read
       (it knows the cluster size): 0 ok, -2 card error */
    int (*read)(void *ctx, void *buf, uint32_t n, int *units);
    void (*close)(void *ctx);
} nm_gt_io_t;

typedef struct { uint32_t lba, count, foff; uint32_t ss; } nm_gt_trk_t;     /* count 0xFFFFFFFF: to its file's end */

typedef struct {
    const nm_gt_io_t *io;
    int phase, kind;
    char img[NM_GT_NAME];               /* the image (.gdi / .cdi / .cue) */
    char open_name[NM_GT_NAME];         /* the file open ("" = none) */
    uint32_t fsize;                     /* its size */
    uint32_t text_len;
    int cue_hd;                         /* the sheet has REM HIGH-DENSITY AREA */
    uint32_t cue_size[NM_GT_FILES];
    uint8_t cue_known[NM_GT_FILES];
    /* the CDI descriptor */
    uint32_t win_off, win_len;          /* the window (in the text buffer) */
    uint32_t cdi_ver, cdi_pos, cdi_sessions, cdi_s, cdi_tracks, cdi_t, cdi_all;
    uint64_t cdi_base;
    int cdi_in;                         /* 0 = at a session header, 1 = inside a session's tracks */
    nm_gt_trk_t trk[NM_GT_TRK];
    int ntrk;
    /* fetching one sector */
    uint32_t want;                      /* the LBA */
    int fst;
    uint32_t f_off, f_len, f_ud;        /* the bytes to read, where the 2048 user bytes start in them */
    /* ISO9660 and the picture */
    uint32_t fs_lba, rel, root_lba, root_secs, dir_i;
    uint32_t pvr_lba, pvr_size, pvr_s, pvr_last;
    nm_pvr_t pvr;
    int img_kind;                       /* NM_GT_IMG_* of the image (kind is the result once the walk has ended) */
    int want_ip;                        /* nm_gt_begin_ip: stop at the file system's first sector (the IP.BIN) */
    uint8_t ip[NM_GT_IP];               /* ... its first NM_GT_IP user bytes, when the step said NM_GT_DONE */
} nm_gt_t;

void nm_gt_begin(nm_gt_t *g, const nm_gt_io_t *io);
/* The same image walk, but it ends at the first sector of the file system's track (the IP.BIN of a GD-ROM's track 3 or a
   CDI's last session): NM_GT_DONE with its first NM_GT_IP user bytes in g->ip (`out` is not written).  For the region check
   before a launch (nm_region.h). */
void nm_gt_begin_ip(nm_gt_t *g, const nm_gt_io_t *io);
/* One step with `units` of card reading.  NM_GT_MORE, NM_GT_DONE (the picture is in `out`, 128 x 128 RGB565),
   NM_GT_NOPIC (no picture: nothing more to do), NM_GT_CARD (the card failed).  `out` is written while it works. */
int nm_gt_step(nm_gt_t *g, int units, uint16_t *out);
/* stop (closes the file through io->close); nm_gt_step then returns NM_GT_NOPIC */
void nm_gt_cancel(nm_gt_t *g);

/* the pure parsers (also for the tests) */
/* GDI text: the data track holding `lba` (1, its file name as a slice of `text`), 0 = none.  want_fs: instead, the track
   the file system starts on (its LBA in t->lba). */
int nm_gt_gdi_find(const char *text, size_t n, int want_fs, uint32_t lba, nm_gt_trk_t *t, const char **name, size_t *nl);
/* 1 when a directory sector holds 0GDTEX.PVR (its extent and size); every record is bounds-checked */
int nm_gt_dir_find(const uint8_t *sec, uint32_t *ext, uint32_t *size);

#endif
