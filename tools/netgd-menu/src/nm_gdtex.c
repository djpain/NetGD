#include <stdio.h>
#include <string.h>
#include "nm_gdtex.h"

#define NONE32  0xFFFFFFFFu
#define HD_LBA  45000u
#define RAW     2352u
#define RAWHEAD (16u + 8u + 2048u)      /* a raw sector up to the end of Mode 2 Form 1's user data */

#define CDI_V2  0x80000004u
#define CDI_V3  0x80000005u
#define CDI_V35 0x80000006u
#define CDI_REC 700u                    /* more than the longest track record (499 bytes with a 255-byte name) */

enum { P_LIST = 0, P_SHEET, P_CUEFS, P_CDI_TAIL, P_CDI_DESC, P_PVD, P_ROOT, P_PVRHEAD, P_PVR, P_END };
enum { GT_WAIT = 0, GT_OK = 2 };          /* with NM_GT_DONE / NM_GT_NOPIC / NM_GT_CARD (distinct) */

/* one instance at a time (the menu has one art panel): the sheet text / CDI window and the sector */
static char text[NM_GT_TEXT];
static uint8_t sec[RAW];
static int full_units;                  /* the units the current step started with */

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int ieqn(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; i++)
        if (lower((unsigned char)a[i]) != lower((unsigned char)b[i])) return 0;
    return 1;
}

/* about the card sector reads of n bytes at off (whether the read fits the step; io->read charges the exact count): the
   sectors spanned, the partial last one counted twice (ngblk reads a lone sector twice) */
static uint32_t span(uint32_t off, uint32_t n)
{
    if (!n) return 0;
    return (off + n - 1) / 512 - off / 512 + 1 + ((off + n) % 512 ? 1u : 0u);
}

/* a file name from a sheet: a plain name in the game folder */
static int name_ok(const char *s, size_t n)
{
    if (!n || n >= NM_GT_NAME) return 0;
    if ((n == 1 && s[0] == '.') || (n == 2 && s[0] == '.' && s[1] == '.')) return 0;
    for (size_t i = 0; i < n; i++)
        if (s[i] == '/' || s[i] == '\\' || s[i] == ':' || s[i] == 0) return 0;
    return 1;
}

/* ---- text tokens ---- */

/* the next line of [*p, e) (without its end); 0 at the end */
static int next_line(const char **p, const char *e, const char **lb, const char **le)
{
    if (*p >= e) return 0;
    *lb = *p;
    while (*p < e && **p != '\n' && **p != '\r') (*p)++;
    *le = *p;
    if (*p < e) (*p)++;
    return 1;
}

/* the next blank-separated field of [*p, e); a "quoted name" may hold blanks.  0 at the end */
static int field(const char **p, const char *e, const char **fb, const char **fe)
{
    while (*p < e && (**p == ' ' || **p == '\t')) (*p)++;
    if (*p >= e) return 0;
    if (**p == '"') {
        *fb = ++*p;
        while (*p < e && **p != '"') (*p)++;
        *fe = *p;
        if (*p < e) (*p)++;
        return 1;
    }
    *fb = *p;
    while (*p < e && **p != ' ' && **p != '\t') (*p)++;
    *fe = *p;
    return 1;
}

static int to_u(const char *b, const char *e, uint32_t *v)
{
    uint32_t x = 0;
    if (b == e || e - b > 9) return 0;
    for (; b < e; b++) {
        if (*b < '0' || *b > '9') return 0;
        x = x * 10 + (uint32_t)(*b - '0');
    }
    *v = x;
    return 1;
}

static int kw(const char *b, const char *e, const char *w)
{
    size_t n = strlen(w);
    return (size_t)(e - b) == n && ieqn(b, w, n);
}

static void skip_bom(const char **p, const char *e)
{
    if (e - *p >= 3 && (uint8_t)(*p)[0] == 0xEF && (uint8_t)(*p)[1] == 0xBB && (uint8_t)(*p)[2] == 0xBF) *p += 3;
}

/* ---- GDI ---- */

typedef struct { uint32_t track, lba, type, ss; const char *name; size_t nl; } gdi_rec_t;

static int gdi_next(const char **p, const char *e, int *lineno, gdi_rec_t *r)
{
    const char *lb, *le;
    while (next_line(p, e, &lb, &le)) {
        const char *q = lb, *fb[5], *fe[5];
        int ok = 1;
        if ((*lineno)++ == 0) continue;                 /* the track count */
        for (int k = 0; k < 5 && ok; k++) ok = field(&q, le, &fb[k], &fe[k]);
        if (!ok) continue;
        if (!to_u(fb[0], fe[0], &r->track) || !to_u(fb[1], fe[1], &r->lba) || !to_u(fb[2], fe[2], &r->type) ||
            !to_u(fb[3], fe[3], &r->ss))
            continue;
        if (r->ss != 2048 && r->ss != RAW) continue;
        r->name = fb[4];
        r->nl = (size_t)(fe[4] - fb[4]);
        return 1;
    }
    return 0;
}

int nm_gt_gdi_find(const char *t0, size_t n, int want_fs, uint32_t lba, nm_gt_trk_t *t, const char **name, size_t *nl)
{
    const char *p = t0, *e = t0 + n;
    gdi_rec_t r, best;
    int lineno = 0, have = 0, have_hd = 0;
    uint32_t next = NONE32;
    skip_bom(&p, e);
    while (gdi_next(&p, e, &lineno, &r)) {
        if (r.type != 4) continue;                      /* data tracks only */
        if (want_fs) {                                  /* the first at or after 45000, else the first */
            int hd = r.lba >= HD_LBA;
            if (!have || (hd && !have_hd) || (hd == have_hd && r.lba < best.lba)) { best = r; have = 1; have_hd = hd; }
        } else if (r.lba <= lba && (!have || r.lba > best.lba)) {
            best = r;
            have = 1;
        }
    }
    if (!have) return 0;
    p = t0;
    lineno = 0;
    skip_bom(&p, e);
    while (gdi_next(&p, e, &lineno, &r))                /* where it ends: the next track of any kind */
        if (r.lba > best.lba && r.lba < next) next = r.lba;
    t->lba = best.lba;
    t->count = next == NONE32 ? NONE32 : next - best.lba;
    t->foff = 0;
    t->ss = best.ss;
    *name = best.name;
    *nl = best.nl;
    if (!want_fs && t->count != NONE32 && lba - t->lba >= t->count) return 0;
    return 1;
}

/* ---- CUE (common/discimg cue.rs) ---- */

static int msf(const char *b, const char *e, uint32_t *v)
{
    uint32_t m, s, f;
    const char *c1 = b, *c2;
    while (c1 < e && *c1 != ':') c1++;
    if (c1 >= e) return 0;
    c2 = c1 + 1;
    while (c2 < e && *c2 != ':') c2++;
    if (c2 >= e) return 0;
    if (!to_u(b, c1, &m) || !to_u(c1 + 1, c2, &s) || !to_u(c2 + 1, e, &f) || m > 9999 || s >= 60 || f >= 75) return 0;
    *v = (m * 60 + s) * 75 + f;
    return 1;
}

static int cue_scan_hd(const char *t0, size_t n)
{
    const char *p = t0, *e = t0 + n, *lb, *le;
    while (next_line(&p, e, &lb, &le)) {
        const char *q = lb, *b1, *e1, *b2, *e2;
        if (field(&q, le, &b1, &e1) && kw(b1, e1, "REM") && field(&q, le, &b2, &e2) && kw(b2, e2, "HIGH-DENSITY")) return 1;
    }
    return 0;
}

/* The data track holding `lba` (want_fs: the one the file system starts on: the first data track of the high-density area,
   or a CD's last data track).  1 found, 2 the size of file *need_k is needed first (its name in *name), 0 none,
   -1 a sheet this does not take. */
static int cue_find(nm_gt_t *g, int want_fs, uint32_t lba, nm_gt_trk_t *t, const char **name, size_t *nl, int *need_k)
{
    const char *p = text, *e = text + g->text_len, *lb, *le;
    uint32_t base = 0, file_ss = 0;
    int k = -1, file_tracks = 0, in_hd = 0, hd_next = 0, eof = 0;
    const char *fn = NULL;
    size_t fnl = 0;
    int o_on = 0, o_data = 0, o_hd = 0;                 /* the open track (INDEX 01 seen) */
    uint32_t o_start = 0, o_idx = 0, o_ss = 0;
    const char *o_fn = NULL;
    size_t o_fnl = 0;
    int c_on = 0, c_data = 0;                           /* a TRACK waiting for its INDEX 01 */
    uint32_t c_ss = 0, c_idx0 = NONE32;
    int have_cand = 0;
    nm_gt_trk_t cand = { 0, 0, 0, 0 };
    const char *cand_fn = NULL;
    size_t cand_fnl = 0;

#define CLOSE_OPEN(endl)                                                                                                  \
    do {                                                                                                                  \
        if (o_on) {                                                                                                       \
            uint32_t E_ = (endl);                                                                                         \
            if (E_ != NONE32 && E_ <= o_start) return -1;                                                                 \
            if (!want_fs && o_data && (!g->cue_hd || o_hd) && lba >= o_start && (E_ == NONE32 || lba < E_)) {             \
                t->lba = o_start; t->count = E_ == NONE32 ? NONE32 : E_ - o_start;                                        \
                if ((uint64_t)o_idx * o_ss > 0xFFFFFFFFull) return -1;                                                    \
                t->foff = o_idx * o_ss; t->ss = o_ss; *name = o_fn; *nl = o_fnl;                                          \
                return 1;                                                                                                 \
            }                                                                                                             \
            o_on = 0;                                                                                                     \
        }                                                                                                                 \
    } while (0)

    skip_bom(&p, e);
    for (;;) {
        const char *q, *kb = NULL, *ke = NULL, *b, *be;
        int is_file;
        if (!next_line(&p, e, &lb, &le)) { eof = 1; lb = le = e; }
        q = lb;
        if (!eof && !field(&q, le, &kb, &ke)) continue;
        is_file = !eof && kw(kb, ke, "FILE");
        if (eof || is_file) {
            if (c_on) return -1;                        /* a track without INDEX 01 */
            /* the file that ended: its size ends its last track and moves the base past it (not needed for the SD area
               of a GD-ROM sheet, whose HD area starts at 45000; nor at the end: the last track runs to its file's end) */
            if (!eof && k >= 0 && file_tracks && !(g->cue_hd && !in_hd) && !g->cue_known[k]) {
                *name = fn; *nl = fnl; *need_k = k;
                return 2;
            }
            if (k >= 0 && o_on) CLOSE_OPEN(g->cue_known[k] && file_ss ? base + g->cue_size[k] / file_ss : NONE32);
            if (eof) break;
            if (k >= 0 && file_tracks && !(g->cue_hd && !in_hd)) {
                base += g->cue_size[k] / file_ss;
                if (base > 0x7FFFFFFFu) return -1;
            }
            if (++k >= NM_GT_FILES) return 0;
            if (!field(&q, le, &b, &be)) return -1;
            fn = b;
            fnl = (size_t)(be - b);
            if (!field(&q, le, &b, &be) || !kw(b, be, "BINARY")) return -1;
            file_ss = 0;
            file_tracks = 0;
        } else if (kw(kb, ke, "REM")) {
            if (field(&q, le, &b, &be) && kw(b, be, "HIGH-DENSITY")) hd_next = 1;
        } else if (kw(kb, ke, "TRACK")) {
            uint32_t no, ss;
            int data = 1;
            if (k < 0 || c_on || !field(&q, le, &b, &be) || !to_u(b, be, &no) || no > 255 || !field(&q, le, &b, &be)) return -1;
            if (kw(b, be, "MODE1/2352") || kw(b, be, "MODE2/2352")) ss = RAW;
            else if (kw(b, be, "MODE1/2048")) ss = 2048;
            else if (kw(b, be, "MODE2/2336")) ss = 2336;
            else if (kw(b, be, "AUDIO")) { ss = RAW; data = 0; }
            else return -1;
            if (file_ss && file_ss != ss) return -1;    /* one sector size per file */
            if (hd_next && !file_ss) {
                if (base < HD_LBA) base = HD_LBA;
                hd_next = 0;
                in_hd = 1;
            }
            file_ss = ss;
            file_tracks = 1;
            c_on = 1; c_data = data; c_ss = ss; c_idx0 = NONE32;
        } else if (kw(kb, ke, "PREGAP")) {
            uint32_t gap;
            if (!c_on || !field(&q, le, &b, &be) || !msf(b, be, &gap)) return -1;
            base += gap;
            if (base > 0x7FFFFFFFu) return -1;
        } else if (kw(kb, ke, "POSTGAP")) {
            return -1;
        } else if (kw(kb, ke, "INDEX")) {
            uint32_t n, tm;
            if (!field(&q, le, &b, &be) || !to_u(b, be, &n) || !field(&q, le, &b, &be) || !msf(b, be, &tm)) return -1;
            if (n == 0) {
                if (!c_on) return -1;
                c_idx0 = tm;
            } else if (n == 1) {
                if (!c_on) return -1;
                CLOSE_OPEN(base + (c_idx0 != NONE32 ? c_idx0 : tm));
                o_on = 1; o_start = base + tm; o_idx = tm; o_ss = c_ss; o_data = c_data; o_hd = in_hd; o_fn = fn; o_fnl = fnl;
                c_on = 0;
                if (want_fs && o_data) {
                    if (g->cue_hd && in_hd) {
                        t->lba = o_start; t->count = NONE32; t->foff = 0; t->ss = o_ss; *name = o_fn; *nl = o_fnl;
                        return 1;
                    }
                    if (!g->cue_hd) {
                        have_cand = 1;
                        cand.lba = o_start; cand.count = NONE32; cand.foff = 0; cand.ss = o_ss;
                        cand_fn = o_fn; cand_fnl = o_fnl;
                    }
                }
            }
        }
    }
#undef CLOSE_OPEN
    if (want_fs && have_cand) { *t = cand; *name = cand_fn; *nl = cand_fnl; return 1; }
    return 0;
}

/* ---- ISO9660 ---- */

int nm_gt_dir_find(const uint8_t *s, uint32_t *ext, uint32_t *size)
{
    uint32_t off = 0;
    while (off + 34 <= 2048) {
        uint32_t len = s[off], nlen;
        if (len == 0) break;                            /* the rest of the sector is padding */
        if (len < 34 || off + len > 2048) break;
        nlen = s[off + 32];
        if (33 + nlen <= len && !(s[off + 25] & 2) && nlen >= 10 && ieqn((const char *)s + off + 33, "0GDTEX.PVR", 10) &&
            (nlen == 10 || s[off + 43] == ';')) {
            *ext = le32(s + off + 2);
            *size = le32(s + off + 10);
            return 1;
        }
        off += len;
    }
    return 0;
}

/* ---- the machine ---- */

void nm_gt_begin(nm_gt_t *g, const nm_gt_io_t *io)
{
    memset(g, 0, sizeof *g);
    g->io = io;
    g->phase = P_LIST;
}

void nm_gt_begin_ip(nm_gt_t *g, const nm_gt_io_t *io)
{
    nm_gt_begin(g, io);
    g->want_ip = 1;
}

static void close_file(nm_gt_t *g)
{
    if (g->open_name[0]) g->io->close(g->io->ctx);
    g->open_name[0] = 0;
}

void nm_gt_cancel(nm_gt_t *g)
{
    if (!g->io) return;
    close_file(g);
    g->phase = P_END;
    g->kind = NM_GT_NOPIC;                              /* the result, once ended */
}

static int open_file(nm_gt_t *g, const char *name, int *units)
{
    uint32_t size = 0;
    int r;
    if (g->open_name[0] && !strcmp(g->open_name, name)) return 0;
    close_file(g);
    r = g->io->open(g->io->ctx, name, &size);
    *units -= NM_GT_OPEN_COST;
    if (r) return r == -1 ? NM_GT_NOPIC : NM_GT_CARD;
    snprintf(g->open_name, sizeof g->open_name, "%s", name);
    g->fsize = size;
    return 0;
}

/* n bytes at off of the open file: GT_OK, GT_WAIT (next step), NM_GT_NOPIC (not in the file), NM_GT_CARD */
static int read_at(nm_gt_t *g, uint32_t off, void *buf, uint32_t n, int *units)
{
    int r;
    uint32_t c = span(off, n);
    if ((uint64_t)off + n > g->fsize) return NM_GT_NOPIC;
    r = g->io->seek(g->io->ctx, off, units);
    if (r < 0) return NM_GT_CARD;
    if (r == 0) return GT_WAIT;
    if ((int)c > *units && *units != full_units) return GT_WAIT;     /* does not fit this step: the next one starts with it */
    if (g->io->read(g->io->ctx, buf, n, units)) return NM_GT_CARD;
    return GT_OK;
}

/* the track and file holding LBA `lba`: GT_OK, GT_WAIT (a CUE file's size was learnt and the step is spent), NOPIC, CARD */
static int resolve(nm_gt_t *g, uint32_t lba, nm_gt_trk_t *t, char *name, int *units)
{
    const char *nm = NULL;
    size_t nl = 0;
    if (g->kind == NM_GT_IMG_GDI) {
        if (!nm_gt_gdi_find(text, g->text_len, 0, lba, t, &nm, &nl)) return NM_GT_NOPIC;
    } else if (g->kind == NM_GT_IMG_CUE) {
        for (;;) {
            int k = 0, r = cue_find(g, 0, lba, t, &nm, &nl, &k);
            if (r == 1) break;
            if (r != 2) return NM_GT_NOPIC;
            if (*units <= 0) return GT_WAIT;
            if (!name_ok(nm, nl)) return NM_GT_NOPIC;
            memcpy(name, nm, nl);
            name[nl] = 0;
            if ((r = open_file(g, name, units)) != 0) return r;
            g->cue_size[k] = g->fsize;
            g->cue_known[k] = 1;
        }
    } else {
        int i;
        for (i = 0; i < g->ntrk; i++)
            if (lba >= g->trk[i].lba && lba - g->trk[i].lba < g->trk[i].count) break;
        if (i == g->ntrk) return NM_GT_NOPIC;
        *t = g->trk[i];
        snprintf(name, NM_GT_NAME, "%s", g->img);
        return GT_OK;
    }
    if (!name_ok(nm, nl)) return NM_GT_NOPIC;
    memcpy(name, nm, nl);
    name[nl] = 0;
    return GT_OK;
}

/* the 2048 user bytes of LBA g->want into sec + g->f_ud: GT_OK, GT_WAIT, NOPIC, CARD */
static int fetch(nm_gt_t *g, int *units)
{
    int r;
    if (g->fst == 0) {
        nm_gt_trk_t t;
        char name[NM_GT_NAME];
        uint64_t off;
        if ((r = resolve(g, g->want, &t, name, units)) != GT_OK) return r;
        off = (uint64_t)t.foff + (uint64_t)(g->want - t.lba) * t.ss;
        if (t.ss == 2048) { g->f_len = 2048; g->f_ud = 0; }
        else if (t.ss == 2336) { off += 8; g->f_len = 2048; g->f_ud = 0; }     /* Mode 2 without sync and header */
        else if (t.ss == RAW) { g->f_len = RAWHEAD; g->f_ud = 16; }
        else return NM_GT_NOPIC;
        if (off + g->f_len > 0xFFFFFFFFull) return NM_GT_NOPIC;
        g->f_off = (uint32_t)off;
        if ((r = open_file(g, name, units)) != 0) return r;
        g->fst = 1;
    }
    if ((r = read_at(g, g->f_off, sec, g->f_len, units)) != GT_OK) return r;
    g->fst = 0;
    if (g->f_len == RAWHEAD) {                          /* raw: Mode 1 at 16, Mode 2 (Form 1) at 24 */
        static const uint8_t sync[12] = { 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 };
        g->f_ud = (!memcmp(sec, sync, 12) && sec[15] == 2) ? 24 : 16;
    }
    return GT_OK;
}

/* ---- CDI descriptor ---- */

static const uint8_t *win(nm_gt_t *g, uint32_t pos, uint32_t n)
{
    if (pos < g->win_off || (uint64_t)pos + n > (uint64_t)g->win_off + g->win_len) return NULL;
    return (const uint8_t *)text + (pos - g->win_off);
}

/* the window from `pos` (up to 4 KiB, to the end of the file) */
static int refill(nm_gt_t *g, uint32_t pos, int *units)
{
    uint32_t n = g->fsize - pos;
    int r;
    if (pos >= g->fsize) return NM_GT_NOPIC;
    if (n > NM_GT_TEXT) n = NM_GT_TEXT;
    if ((r = read_at(g, pos, text, n, units)) != GT_OK) return r;
    g->win_off = pos;
    g->win_len = n;
    return GT_OK;
}

/* One track record at g->cdi_pos (cdirip's CDI_read_track; Flycast cdipsr.cpp).  The window holds CDI_REC bytes from it, or
   the file's end.  GT_OK (cdi_pos moved on) or NOPIC. */
static int cdi_track(nm_gt_t *g)
{
    static const uint8_t mark[10] = { 0, 0, 1, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF };
    uint32_t q = g->cdi_pos, pregap, len, mode, start, total, rmode, ss;
    uint64_t foff, first, lba;
    const uint8_t *b;
#define AT(o, n) do { if (!(b = win(g, (o), (n)))) return NM_GT_NOPIC; } while (0)
    AT(q, 4); q += 4; if (le32(b)) q += 8;
    AT(q, 20);
    if (memcmp(b, mark, 10) || memcmp(b + 10, mark, 10)) return NM_GT_NOPIC;
    q += 24;
    AT(q, 1); q += 1u + b[0];
    q += 19;
    AT(q, 4); q += 4; if (le32(b) == 0x80000000u) q += 8;
    q += 2;
    AT(q, 8); pregap = le32(b); len = le32(b + 4); q += 8 + 6;
    AT(q, 4); mode = le32(b); q += 4 + 12;
    AT(q, 8); start = le32(b); total = le32(b + 4); q += 8 + 16;
    AT(q, 4); rmode = le32(b); q += 4 + 29;
    if (g->cdi_ver != CDI_V2) { q += 5; AT(q, 4); q += 4; if (le32(b) == 0xFFFFFFFFu) q += 78; }
#undef AT
    ss = rmode == 0 ? 2048 : rmode == 1 ? 2336 : rmode == 2 ? RAW : 0;
    if (!ss || mode > 2) return NM_GT_NOPIC;
    /* cdi.rs: the data starts past the track's pregap; its LBA is start + pregap - 150 (sectors below LBA 0 skipped) */
    foff = g->cdi_base + (uint64_t)pregap * ss;
    first = (uint64_t)start + pregap;
    if (first >= 150) lba = first - 150;
    else {
        uint32_t sh = (uint32_t)(150 - first);
        if (sh >= len) len = 0;
        else { foff += (uint64_t)sh * ss; len -= sh; }
        lba = 0;
    }
    g->cdi_base += (uint64_t)total * ss;
    if (g->cdi_base > g->fsize) return NM_GT_NOPIC;
    if (mode != 0 && len && g->ntrk < NM_GT_TRK && foff < g->fsize && lba + len <= 0xFFFFFFFFull) {
        nm_gt_trk_t *t = &g->trk[g->ntrk++];
        t->lba = (uint32_t)lba; t->count = len; t->foff = (uint32_t)foff; t->ss = ss;
    }
    g->cdi_pos = q;
    return GT_OK;
}

static int cdi_desc(nm_gt_t *g, int *units)
{
    const uint8_t *b;
    int r;
    while (g->cdi_s < g->cdi_sessions) {
        if (!g->cdi_in) {
            /* a session header is 2 bytes: one that starts in the file's last byte never fits a window (refill would
               succeed with that 1 byte for ever: a read of the card every frame) */
            if (g->cdi_pos >= g->fsize || g->fsize - g->cdi_pos < 2) return NM_GT_NOPIC;
            if (!(b = win(g, g->cdi_pos, 2))) {
                if ((r = refill(g, g->cdi_pos, units)) != GT_OK) return r;
                continue;
            }
            g->cdi_tracks = le16(b);
            g->cdi_pos += 2;
            g->cdi_t = 0;
            if (!g->cdi_tracks) { g->cdi_s++; continue; }               /* an open session */
            g->cdi_all += g->cdi_tracks;
            if (g->cdi_all > 99) return NM_GT_NOPIC;
            g->ntrk = 0;                                                /* only the last session's tracks are kept */
            g->cdi_in = 1;
            continue;
        }
        if (g->cdi_t == g->cdi_tracks) {
            g->cdi_pos += g->cdi_ver == CDI_V2 ? 12 : 13;               /* CDI_skip_next_session */
            g->cdi_s++;
            g->cdi_in = 0;
            continue;
        }
        {
            uint32_t want = g->fsize - g->cdi_pos;
            if (g->cdi_pos >= g->fsize) return NM_GT_NOPIC;
            if (want > CDI_REC) want = CDI_REC;
            if (!win(g, g->cdi_pos, want)) {
                if ((r = refill(g, g->cdi_pos, units)) != GT_OK) return r;
                continue;
            }
        }
        if ((r = cdi_track(g)) != GT_OK) return r;
        g->cdi_t++;
    }
    if (!g->ntrk) return NM_GT_NOPIC;
    g->fs_lba = g->trk[0].lba;
    return GT_OK;
}

/* ---- the phases ---- */

static int phase(nm_gt_t *g, int *u, uint16_t *out)
{
    int r;
    switch (g->phase) {
    case P_LIST:
        g->kind = g->io->image(g->io->ctx, g->img, sizeof g->img);
        g->img_kind = g->kind;                          /* kept: kind becomes the result when the walk ends */
        *u = 0;                                         /* a directory listing: the step's work */
        if (g->kind < 0) return NM_GT_CARD;
        if (g->kind == NM_GT_IMG_NONE || !g->img[0]) return NM_GT_NOPIC;
        g->phase = g->kind == NM_GT_IMG_CDI ? P_CDI_TAIL : P_SHEET;
        return GT_OK;

    case P_SHEET: {
        uint32_t n;
        if ((r = open_file(g, g->img, u)) != 0) return r;
        n = g->fsize < NM_GT_TEXT ? g->fsize : NM_GT_TEXT;
        if (!n) return NM_GT_NOPIC;
        if ((r = read_at(g, 0, text, n, u)) != GT_OK) return r;
        if (g->fsize > NM_GT_TEXT)                      /* cut: drop the last, partial line */
            while (n && text[n - 1] != '\n' && text[n - 1] != '\r') n--;
        g->text_len = n;
        *u = 0;
        if (g->kind == NM_GT_IMG_GDI) {
            nm_gt_trk_t t;
            const char *nm;
            size_t nl;
            if (!nm_gt_gdi_find(text, n, 1, 0, &t, &nm, &nl)) return NM_GT_NOPIC;
            g->fs_lba = t.lba;
            g->phase = P_PVD;
        } else {
            g->cue_hd = cue_scan_hd(text, n);
            g->phase = P_CUEFS;
        }
        return GT_OK;
    }

    case P_CUEFS: {
        nm_gt_trk_t t;
        const char *nm;
        size_t nl;
        int k = 0;
        char name[NM_GT_NAME];
        r = cue_find(g, 1, 0, &t, &nm, &nl, &k);
        if (r == 1) { g->fs_lba = t.lba; g->phase = P_PVD; return GT_OK; }
        if (r != 2 || !name_ok(nm, nl)) return NM_GT_NOPIC;
        memcpy(name, nm, nl);
        name[nl] = 0;
        if ((r = open_file(g, name, u)) != 0) return r;
        g->cue_size[k] = g->fsize;
        g->cue_known[k] = 1;
        return GT_OK;
    }

    case P_CDI_TAIL: {
        const uint8_t *b;
        uint32_t o, desc;
        if ((r = open_file(g, g->img, u)) != 0) return r;
        if (g->fsize < 16 || g->fsize == NONE32) return NM_GT_NOPIC;
        /* the last 4 KiB: the trailer, and with it the descriptor of most images */
        if ((r = refill(g, g->fsize > NM_GT_TEXT ? g->fsize - NM_GT_TEXT : 0, u)) != GT_OK) return r;
        b = win(g, g->fsize - 8, 8);
        if (!b) return NM_GT_NOPIC;
        g->cdi_ver = le32(b);
        o = le32(b + 4);
        if (g->cdi_ver == CDI_V35) {
            if (o < 16 || o > g->fsize) return NM_GT_NOPIC;
            desc = g->fsize - o;
        } else if (g->cdi_ver == CDI_V3 || g->cdi_ver == CDI_V2) {
            if (o == 0 || o > g->fsize || g->fsize - o < 16) return NM_GT_NOPIC;
            desc = o;
        } else return NM_GT_NOPIC;
        g->cdi_pos = desc;
        g->cdi_sessions = 0;                            /* read by P_CDI_DESC */
        g->phase = P_CDI_DESC;
        return GT_OK;
    }

    case P_CDI_DESC:
        if (!g->cdi_sessions) {                         /* the descriptor's start was not in the window yet */
            const uint8_t *b = win(g, g->cdi_pos, 2);
            if (!b) {
                if ((r = refill(g, g->cdi_pos, u)) != GT_OK) return r;
                return GT_OK;
            }
            g->cdi_sessions = le16(b);
            if (!g->cdi_sessions || g->cdi_sessions > 99) return NM_GT_NOPIC;
            g->cdi_pos += 2;
        }
        if ((r = cdi_desc(g, u)) != GT_OK) return r;
        g->phase = P_PVD;
        return GT_OK;

    case P_PVD: {
        const uint8_t *s;
        uint32_t rlba, rsize;
        if (g->fs_lba > NONE32 - 64) return NM_GT_NOPIC;
        if (g->want_ip) {                               /* nm_gt_begin_ip: the IP.BIN's first sector, then done */
            g->want = g->fs_lba;
            if ((r = fetch(g, u)) != GT_OK) return r;
            memcpy(g->ip, sec + g->f_ud, NM_GT_IP);
            return NM_GT_DONE;
        }
        g->want = g->fs_lba + 16;
        if ((r = fetch(g, u)) != GT_OK) return r;
        s = sec + g->f_ud;
        if (s[0] != 1 || memcmp(s + 1, "CD001", 5) || le16(s + 128) != 2048 || s[156] < 34) return NM_GT_NOPIC;
        rlba = le32(s + 158);
        rsize = le32(s + 166);
        g->rel = 0;
        if (rlba < g->fs_lba + 17) {                    /* written from LBA 0: relative to the track */
            if ((uint64_t)rlba + g->fs_lba > NONE32 - 64) return NM_GT_NOPIC;
            g->rel = g->fs_lba;
        }
        g->root_lba = rlba + g->rel;
        g->root_secs = rsize / 2048 + (rsize % 2048 ? 1 : 0);
        if (!g->root_secs) return NM_GT_NOPIC;
        if (g->root_secs > NM_GT_ROOT_SECS) g->root_secs = NM_GT_ROOT_SECS;
        if (g->root_lba > NONE32 - NM_GT_ROOT_SECS) return NM_GT_NOPIC;
        g->dir_i = 0;
        g->phase = P_ROOT;
        return GT_OK;
    }

    case P_ROOT: {
        uint32_t ext, size;
        g->want = g->root_lba + g->dir_i;
        if ((r = fetch(g, u)) != GT_OK) return r;
        if (nm_gt_dir_find(sec + g->f_ud, &ext, &size)) {
            if (size < 16 || size > 4u * 1024 * 1024) return NM_GT_NOPIC;
            if ((uint64_t)ext + g->rel + 2048 > NONE32) return NM_GT_NOPIC;
            g->pvr_lba = ext + g->rel;
            g->pvr_size = size;
            g->phase = P_PVRHEAD;
            return GT_OK;
        }
        if (++g->dir_i >= g->root_secs) return NM_GT_NOPIC;
        return GT_OK;
    }

    case P_PVRHEAD: {
        uint32_t n = g->pvr_size < 2048 ? g->pvr_size : 2048;
        g->want = g->pvr_lba;
        if ((r = fetch(g, u)) != GT_OK) return r;
        if (nm_pvr_head(&g->pvr, sec + g->f_ud, n, g->pvr_size, out)) return NM_GT_NOPIC;
        if (nm_pvr_feed(&g->pvr, 0, sec + g->f_ud, n, out) == 1) return NM_GT_DONE;
        g->pvr_s = g->pvr.lo / 2048;
        if (g->pvr_s < 1) g->pvr_s = 1;
        g->pvr_last = (g->pvr.hi - 1) / 2048;
        if (g->pvr_s > g->pvr_last) return NM_GT_NOPIC;
        g->phase = P_PVR;
        return GT_OK;
    }

    case P_PVR: {
        uint32_t off = g->pvr_s * 2048, n = g->pvr_size - off;
        if (n > 2048) n = 2048;
        g->want = g->pvr_lba + g->pvr_s;
        if ((r = fetch(g, u)) != GT_OK) return r;
        r = nm_pvr_feed(&g->pvr, off, sec + g->f_ud, n, out);
        if (r == 1) return NM_GT_DONE;
        if (r < 0 || ++g->pvr_s > g->pvr_last) return NM_GT_NOPIC;
        return GT_OK;
    }
    }
    return NM_GT_NOPIC;
}

int nm_gt_step(nm_gt_t *g, int units, uint16_t *out)
{
    int u = units;
    if (!g->io) return NM_GT_NOPIC;
    if (g->phase == P_END) return g->kind;
    full_units = units;
    while (u > 0) {
        int r = phase(g, &u, out);
        if (r == GT_OK) continue;
        if (r == GT_WAIT) return NM_GT_MORE;
        close_file(g);
        g->phase = P_END;
        g->kind = r;                                    /* NM_GT_DONE / NOPIC / CARD from now on */
        return r;
    }
    return NM_GT_MORE;
}
