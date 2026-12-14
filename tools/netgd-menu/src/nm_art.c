#include <stdio.h>
#include <string.h>
#include "nm_art.h"

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }

int nm_art_check_header(const uint8_t *h)
{
    if (memcmp(h, "NGAR", 4)) return -1;
    if (le16(h + 4) != 1) return -1;
    if (le16(h + 6) != NM_ART_PW || le16(h + 8) != NM_ART_PH) return -1;
    return 0;
}

void nm_art_init(nm_art_t *a)
{
    memset(a, 0, sizeof *a);
}

static void close_f(nm_art_t *a)
{
    if (a->open) f_close(&a->f);
    a->open = 0;
    a->cp_ok = 0;
    a->cp_goal = 0;
}

void nm_art_cancel(nm_art_t *a)
{
    if (a->state == NM_ART_DISC) nm_gt_cancel(&a->gt);
    close_f(a);
    a->state = NM_ART_NONE;
    a->folder[0] = 0;
    a->got = 0;
    a->src = NM_ART_SRC_NONE;
}

void nm_art_select(nm_art_t *a, const char *folder, uint32_t now)
{
    if (folder && !strcmp(folder, a->folder) && a->state != NM_ART_NONE) return;
    if (!folder && a->state == NM_ART_NONE) return;
    nm_art_cancel(a);
    if (!folder || !folder[0]) return;
    snprintf(a->folder, sizeof a->folder, "%s", folder);
    a->since = now;
    a->state = NM_ART_WAIT;
}

static void fail(nm_art_t *a)
{
    close_f(a);
    a->state = NM_ART_FAILED;
}

/* ---- the game folder's files for nm_gdtex (read-only FatFs on the light mount, through a->f) ---- */

static int ieq_ext(const char *name, const char *ext)
{
    const char *d = strrchr(name, '.');
    if (!d) return 0;
    for (d++; *d && *ext; d++, ext++) {
        char c = *d;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if (c != *ext) return 0;
    }
    return !*d && !*ext;
}

/* the image as the firmware takes it: the first .gdi, else the first .cdi, else the first .cue (nm_scan.c list_folder) */
static int io_image(void *c, char *name, size_t n)
{
    nm_art_t *a = (nm_art_t *)c;
    char dir[NM_FOLDER_MAX + 8];
    DIR d;
    FILINFO fi;
    int best = NM_GT_IMG_NONE;
    snprintf(dir, sizeof dir, "0:/%s", a->folder);
    if (f_opendir(&d, dir) != FR_OK) return -2;
    for (;;) {
        int k;
        fi.fname[0] = 0;
        if (f_readdir(&d, &fi) != FR_OK) { f_closedir(&d); return -2; }
        if (!fi.fname[0]) break;
        if (fi.fattrib & AM_DIR) continue;
        k = ieq_ext(fi.fname, "GDI") ? NM_GT_IMG_GDI : ieq_ext(fi.fname, "CDI") ? NM_GT_IMG_CDI :
            ieq_ext(fi.fname, "CUE") ? NM_GT_IMG_CUE : NM_GT_IMG_NONE;
        if (k != NM_GT_IMG_NONE && (best == NM_GT_IMG_NONE || k < best) && strlen(fi.fname) < n) {
            best = k;
            snprintf(name, n, "%s", fi.fname);
        }
    }
    f_closedir(&d);
    return best;
}

static int io_open(void *c, const char *name, uint32_t *size)
{
    nm_art_t *a = (nm_art_t *)c;
    char path[NM_FOLDER_MAX + NM_GT_NAME + 8];
    FRESULT r;
    close_f(a);
    snprintf(path, sizeof path, "0:/%s/%s", a->folder, name);
    r = f_open(&a->f, path, FA_READ);
    if (r == FR_NO_FILE || r == FR_NO_PATH || r == FR_INVALID_NAME) return -1;
    if (r != FR_OK) return -2;
    a->open = 1;
    *size = (uint32_t)f_size(&a->f);
    return 0;
}

/* Go to `off`.  FatFs walks a file's cluster chain from its start (or from the current cluster when going forward) inside
   one f_lseek, which on a big, fragmented image could read hundreds of FAT sectors in one frame.  So the walk is done here
   one cluster per f_lseek (each reads at most one FAT sector, 2 units: the window moves when it does), stopping when the units are
   spent.  A far walk leaves a copy of the FIL NM_ART_CP_LAG before its target (read-only file: a copy is a second handle
   on the same position). */
static int io_seek(void *c, uint32_t off, int *units)
{
    nm_art_t *a = (nm_art_t *)c;
    FIL *fp = &a->f;
    FATFS *fs = fp->obj.fs;
    uint32_t bcs, tgt, steps = 0;
    LBA_t ws;
    if (!a->open || !fs) return -2;
    if ((uint32_t)fp->fptr == off) return 1;
    if (*units <= 0) return 0;
    bcs = (uint32_t)fs->csize * 512u;
    if (!bcs) return -2;
    tgt = off - off % bcs;
    if (off < (uint32_t)fp->fptr) {
        if (off > 0 && (off - 1) / bcs >= ((uint32_t)fp->fptr - 1) / bcs) {
            /* the same cluster: f_lseek below does not walk */
        } else if (a->cp_ok && (uint32_t)a->cp.fptr <= off) {
            *fp = a->cp;
        } else if (f_lseek(fp, 0) != FR_OK) {
            return -2;
        }
    }
    if (tgt > NM_ART_CP_LAG && tgt - NM_ART_CP_LAG > (uint32_t)fp->fptr + NM_ART_CP_LAG)
        a->cp_goal = (tgt - NM_ART_CP_LAG) / bcs * bcs;
    while ((uint32_t)fp->fptr < tgt) {
        uint32_t next = ((uint32_t)fp->fptr / bcs + 1) * bcs;
        if (next > tgt) break;
        ws = fs->winsect;
        if (f_lseek(fp, next) != FR_OK || (uint32_t)fp->fptr != next) return -2;
        if (fs->winsect != ws) *units -= 2;                     /* a FAT sector (read twice by ngblk) */
        if (a->cp_goal && next == a->cp_goal) { a->cp = *fp; a->cp_ok = 1; a->cp_goal = 0; }
        if ((uint32_t)fp->fptr >= tgt) break;
        if (*units <= 0 || ++steps >= 8192) return 0;           /* 8192: the CPU's share of a frame */
    }
    ws = fs->winsect;
    if (f_lseek(fp, off) != FR_OK || (uint32_t)fp->fptr != off) return -2;
    if (fs->winsect != ws) *units -= 2;
    if (off % 512) *units -= 2;                                 /* the partial sector read into the FIL's buffer */
    return 1;
}

/* The card reads FatFs makes for n bytes from the position: a partial first or last sector goes through the FIL's buffer
   (one sector: ngblk reads it twice; a partial first one is already there, from the seek or the read before), whole sectors are read
   straight, one command per run inside a cluster (a run of one sector: twice), and each cluster crossed may load a FAT
   sector (twice), seen as the FAT window moving. */
static int io_read(void *c, void *buf, uint32_t n, int *units)
{
    nm_art_t *a = (nm_art_t *)c;
    FIL *fp = &a->f;
    FATFS *fs = fp->obj.fs;
    UINT br = 0;
    uint32_t off, end, bcs, cost = 0, s, e;
    LBA_t ws;
    if (!a->open || !fs) return -2;
    off = (uint32_t)fp->fptr;
    end = off + n;
    bcs = (uint32_t)fs->csize * 512u;
    if (n) {
        s = (off + 511) / 512;                                  /* the whole sectors: [s, e) */
        e = end / 512;
        if (end % 512 && (end - 1) / 512 >= s) cost += 2;       /* the partial last sector */
        while (s < e) {                                         /* the runs inside a cluster */
            uint32_t ce = ((s * 512u) / bcs + 1) * (bcs / 512u), k = (ce < e ? ce : e) - s;
            cost += k == 1 ? 2 : k;
            s += k;
        }
    }
    ws = fs->winsect;
    if (f_read(fp, buf, n, &br) != FR_OK || br != n) return -2;
    if (fs->winsect != ws) cost += 2;
    *units -= (int)cost;
    return 0;
}

static void io_close(void *c)
{
    close_f((nm_art_t *)c);
}

static nm_gt_io_t ff_io = { NULL, io_image, io_open, io_seek, io_read, io_close };

static void start_disc(nm_art_t *a)
{
    close_f(a);
    ff_io.ctx = a;
    nm_gt_begin(&a->gt, &ff_io);
    a->state = NM_ART_DISC;
}

void nm_art_step(nm_art_t *a, uint32_t now)
{
    static uint8_t buf[NM_ART_CHUNK];
    UINT br = 0;
    if (a->state == NM_ART_WAIT) {
        char path[NM_FOLDER_MAX + 16];
        uint8_t hdr[NM_ART_HDR];
        FRESULT r;
        if ((int32_t)(now - a->since) < NM_ART_DEBOUNCE_MS) return;
        snprintf(path, sizeof path, "0:/%s/NETGD.ART", a->folder);
        r = f_open(&a->f, path, FA_READ);
        if (r == FR_NO_FILE || r == FR_NO_PATH) { start_disc(a); return; }     /* no picture of the user's: the disc's */
        if (r != FR_OK) { a->state = NM_ART_FAILED; return; }
        a->open = 1;
        if (f_size(&a->f) < NM_ART_HDR + NM_ART_BYTES) { start_disc(a); return; }
        if (f_read(&a->f, hdr, sizeof hdr, &br) != FR_OK || br != sizeof hdr) { fail(a); return; }
        if (nm_art_check_header(hdr) != 0) { start_disc(a); return; }
        a->got = 0;
        a->state = NM_ART_LOADING;
        return;
    }
    if (a->state == NM_ART_LOADING) {
        uint32_t n = NM_ART_BYTES - a->got;
        if (n > NM_ART_CHUNK) n = NM_ART_CHUNK;
        if (f_read(&a->f, buf, n, &br) != FR_OK || br != n) { fail(a); return; }
        for (uint32_t i = 0; i < n; i += 2) a->px[(a->got + i) / 2] = (uint16_t)(buf[i] | buf[i + 1] << 8);
        a->got += n;
        if (a->got >= NM_ART_BYTES) {
            close_f(a);
            a->state = NM_ART_READY;
            a->src = NM_ART_SRC_FILE;
        }
        return;
    }
    if (a->state == NM_ART_DISC) {
        int r = nm_gt_step(&a->gt, NM_GT_UNITS, a->px);
        if (r == NM_GT_DONE) { close_f(a); a->state = NM_ART_READY; a->src = NM_ART_SRC_DISC; }
        else if (r != NM_GT_MORE) fail(a);
    }
}

int nm_art_read_ip(nm_art_t *a, const char *folder, uint8_t *ip, int *gd)
{
    int r = NM_GT_MORE;
    nm_art_cancel(a);
    if (!folder || !folder[0] || strlen(folder) > NM_FOLDER_MAX) return -1;
    snprintf(a->folder, sizeof a->folder, "%s", folder);
    ff_io.ctx = a;
    nm_gt_begin_ip(&a->gt, &ff_io);
    a->state = NM_ART_DISC;
    /* every step makes progress (a file opened, a window or a sector read): 256 steps of 1024 units is far more than a
       sheet, a CDI descriptor and one sector need; a pathological image just ends as "none" */
    for (int i = 0; i < 256 && r == NM_GT_MORE; i++) r = nm_gt_step(&a->gt, 1024, a->px);
    if (r == NM_GT_DONE) memcpy(ip, a->gt.ip, NM_GT_IP);
    if (gd) *gd = r == NM_GT_DONE && (a->gt.img_kind == NM_GT_IMG_GDI || (a->gt.img_kind == NM_GT_IMG_CUE && a->gt.cue_hd));
    nm_art_cancel(a);
    return r == NM_GT_DONE ? 0 : r == NM_GT_CARD ? -2 : -1;
}

const uint16_t *nm_art_pixels(const nm_art_t *a)
{
    return a->state == NM_ART_READY ? a->px : NULL;
}
