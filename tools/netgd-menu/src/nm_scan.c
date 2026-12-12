#include <stdio.h>
#include <string.h>
#include "nm_scan.h"
#include "nm_slot.h"
#include "nm_text.h"
#include "nm_ipbin.h"
#include "manifest.h"

#define SMALL_MAX 4096

static int ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'a' && x <= 'z') x = (char)(x - 32);
        if (y >= 'a' && y <= 'z') y = (char)(y - 32);
        if (x != y) return 0;
    }
    return *a == *b;
}

static const char *ext_of(const char *name)
{
    const char *d = strrchr(name, '.');
    return d ? d + 1 : "";
}

/* the first `cap` bytes of a file (one f_read).  0 ok, -1 cannot be read */
static int read_small(const char *path, void *buf, UINT cap, UINT *got)
{
    FIL f;
    UINT br = 0;
    FRESULT r;
    *got = 0;
    if (f_open(&f, path, FA_READ) != FR_OK) return -1;
    r = f_read(&f, buf, cap, &br);
    f_close(&f);
    if (r != FR_OK) return -1;
    *got = br;
    return 0;
}

/* ---- a folder's entries (the scan, and folder 01 for the Toolbox) ---- */

typedef struct {
    int has_gdi, has_cdi, has_cue, has_ngp, has_ckp, has_cfg, has_nametxt, has_tag;
    char gdi[NG_FNAME_BUF], cdi[NG_FNAME_BUF];      /* the first of each */
} folder_t;

#define TB_TAG "NETGD-MGR.TAG"      /* netgd-mgr's MGR_SELF_TAG: make toolsdisc puts it next to the CDI */

static int list_folder(const char *dir, folder_t *f)
{
    DIR d;
    FILINFO fi;
    memset(f, 0, sizeof *f);
    if (f_opendir(&d, dir) != FR_OK) return -1;
    for (;;) {
        fi.fname[0] = 0;
        if (f_readdir(&d, &fi) != FR_OK) { f_closedir(&d); return -1; }
        if (!fi.fname[0]) break;
        if (fi.fattrib & AM_DIR) continue;
        if (ieq(fi.fname, "NETGD.CKP")) f->has_ckp = 1;
        else if (ieq(fi.fname, "GAME.CFG")) f->has_cfg = 1;
        else if (ieq(fi.fname, "NAME.TXT")) f->has_nametxt = 1;
        else if (ieq(fi.fname, TB_TAG)) f->has_tag = 1;
        else if (ieq(ext_of(fi.fname), "GDI")) {
            if (!f->has_gdi) snprintf(f->gdi, sizeof f->gdi, "%s", fi.fname);
            f->has_gdi = 1;
        } else if (ieq(ext_of(fi.fname), "CDI")) {
            if (!f->has_cdi) snprintf(f->cdi, sizeof f->cdi, "%s", fi.fname);
            f->has_cdi = 1;
        } else if (ieq(ext_of(fi.fname), "CUE")) f->has_cue = 1;            /* b4 serves cue/bin (R230) */
        else if (ieq(ext_of(fi.fname), "NGP")) f->has_ngp = 1;
    }
    f_closedir(&d);
    return 0;
}

/* the IP.BIN title of a GDI's high-density track: 1 found, 0 none, -1 read error.  info (may be NULL): its disc fields */
static int gdi_title(const char *dir, const char *gdi, char *out, size_t outn, nm_ipinfo_t *info)
{
    static uint8_t buf[SMALL_MAX];
    char path[NG_PATH_BUF + NG_FNAME_BUF + 2], track[NM_FOLDER_MAX + 1];
    unsigned ss = 0;
    UINT got;
    out[0] = 0;
    snprintf(path, sizeof path, "%s/%s", dir, gdi);
    if (read_small(path, buf, sizeof buf, &got) != 0) return -1;
    if (!nm_gdi_track3((const char *)buf, got, track, sizeof track, &ss)) return 0;
    snprintf(path, sizeof path, "%s/%s", dir, track);
    if (read_small(path, buf, ss, &got) != 0) return -1;
    if (info) nm_ipbin_info(buf, got, ss, info);
    return nm_ipbin_title(buf, got, ss, out, outn);
}

/* ---- the CDI's boot track (the same arithmetic as netgd-mgr's mgr_cdi_boot and common/discimg cdi.rs) ---- */

#define CDI_MAX_TRACKS 99
#define CDI_SECTOR_MAX 2352

/* n bytes at off: 0 = all of them, -1 past the end of the file (the format), -2 FatFs failed (the card) */
static int rd_at(FIL *fp, uint32_t off, void *buf, uint32_t n)
{
    UINT got = 0;
    if ((uint64_t)off + n > (uint64_t)f_size(fp)) return -1;
    if (f_lseek(fp, (FSIZE_t)off) != FR_OK) return -2;
    if (f_read(fp, buf, (UINT)n, &got) != FR_OK || got != n) return -2;
    return 0;
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static uint32_t cdi_sector_size(uint32_t read_mode)
{
    return read_mode == 0 ? 2048u : read_mode == 1 ? 2336u : read_mode == 2 ? 2352u : 0u;
}

/* the file offset and stored sector size of the first track of the last session (the track the Dreamcast boots).
   0 ok, -1 not a CDI this understands (v3 / v3.5 only, as the firmware), -2 the card could not be read */
static int cdi_boot(FIL *fp, uint32_t *off, uint32_t *ssz)
{
    uint8_t tail[8], one, sh[7], head[25], td[188];
    uint32_t flen = (uint32_t)f_size(fp), ver, o, desc, cur;
    uint64_t base = 0;
    int ntracks = 0, have = 0, r;
    if ((uint64_t)f_size(fp) > 0xFFFFFFFFull || flen < 16) return -1;
    if ((r = rd_at(fp, flen - 8, tail, 8)) != 0) return r;
    ver = le32(tail);
    o = le32(tail + 4);
    if (ver == 0x80000006u) {                   /* v3.5: counted back from the end */
        if (o < 16 || o > flen) return -1;
        desc = flen - o;
    } else if (ver == 0x80000005u) {            /* v3: from the start */
        if (o == 0 || o > flen || flen - o < 16) return -1;
        desc = o;
    } else return -1;
    if ((r = rd_at(fp, desc, &one, 1)) != 0) return r;
    cur = desc + 1;
    for (unsigned s = 0; s < one; s++) {
        uint32_t tc;
        if ((r = rd_at(fp, cur, sh, 7)) != 0) return r;
        tc = (uint32_t)sh[1] | (uint32_t)sh[2] << 8;
        cur += 7;
        for (uint32_t ti = 0; ti < tc; ti++) {
            uint32_t td_at, ss, pregap, total;
            uint64_t foff;
            if (++ntracks > CDI_MAX_TRACKS) return -1;
            if ((r = rd_at(fp, cur, head, 25)) != 0) return r;
            td_at = cur + 25u + head[24] + 31u;
            if (td_at < cur) return -1;
            if ((r = rd_at(fp, td_at, td, 188)) != 0) return r;
            pregap = le32(td + 2);
            total = le32(td + 36);
            ss = cdi_sector_size(le32(td + 56));
            if (!ss) return -1;
            foff = base + (uint64_t)pregap * ss;
            if (ti == 0) {                      /* the first track of every session: the last one boots */
                if (foff + ss <= flen) { *off = (uint32_t)foff; *ssz = ss; have = 1; }
                else have = 0;
            }
            base += (uint64_t)total * ss;
            if (base > flen) return -1;
            cur = td_at + (ti + 1 == tc ? 188u : 180u);
        }
    }
    return have ? 0 : -1;
}

/* the IP.BIN title of a CDI's boot track: 1 found, 0 none (not a CDI this reads, no IP.BIN), -1 read error */
static int cdi_title(const char *dir, const char *cdi, char *out, size_t outn)
{
    static uint8_t sec[CDI_SECTOR_MAX];
    char path[NG_PATH_BUF + NG_FNAME_BUF + 2];
    uint32_t off = 0, ss = 0;
    FIL f;
    int r;
    out[0] = 0;
    snprintf(path, sizeof path, "%s/%s", dir, cdi);
    if (f_open(&f, path, FA_READ) != FR_OK) return -1;
    r = cdi_boot(&f, &off, &ss);
    if (r == 0) r = ss <= sizeof sec ? rd_at(&f, off, sec, ss) : -1;
    f_close(&f);
    if (r == -2) return -1;
    if (r != 0) return 0;
    return nm_ipbin_title_any(sec, ss, out, outn);
}

/* NM_F_TAGGED / NM_F_TOOLBOX / NM_F_TBUNSURE of a listed folder.  The image is the one the firmware takes (.gdi, then
   .cdi, then .cue), as netgd-mgr's mgr_title_get; a CUE's title is not read here: unsure. */
static int tb_flags(const char *dir, const folder_t *f)
{
    char title[NM_TITLE_MAX + 1];
    int r;
    if (!f->has_tag) return 0;
    if (f->has_gdi) r = gdi_title(dir, f->gdi, title, sizeof title, NULL);
    else if (f->has_cdi) r = cdi_title(dir, f->cdi, title, sizeof title);
    else if (f->has_cue) return NM_F_TAGGED | NM_F_TBUNSURE;
    else return NM_F_TAGGED;                                    /* no image: not the Toolbox (netgd-mgr: no IP.BIN) */
    if (r < 0) return NM_F_TAGGED | NM_F_TBUNSURE;
    return NM_F_TAGGED | (r > 0 && !strcmp(title, NM_TOOLBOX_TITLE) ? NM_F_TOOLBOX : 0);
}

/* The scan has finished (state DONE).  The Toolbox: exactly one DC TOOLBOX folder on the whole card, and nothing that
   could hide a second one (nm_scan.h).  Found in the list: it is taken out (selecting it would only start this menu
   again); found in folder 01 (not listed): only remembered. */
static void scan_done(nm_scan_t *sc)
{
    nm_list_t *l = sc->list;
    int hit = -1, n = 0;
    sc->state = NM_SCAN_DONE;
    if (!sc->toolbox || sc->failed || l->truncated || l->duplicate) return;
    if (sc->slot1_flags & NM_F_TBUNSURE) return;
    if (!sc->show_slot1 && (sc->slot1_flags & NM_F_TOOLBOX)) n++;
    for (int i = 0; i < l->count; i++) {
        if (l->items[i].state == NM_ST_ERROR || (l->items[i].flags & NM_F_TBUNSURE)) return;
        if (l->items[i].flags & NM_F_TOOLBOX) { n++; hit = i; }
    }
    if (n != 1) return;
    sc->self_found = 1;
    if (hit < 0) {                                              /* folder 01 itself */
        sc->self_number = 1;
        snprintf(sc->self_folder, sizeof sc->self_folder, "%s", sc->slot1);
        return;
    }
    sc->self_number = l->items[hit].number;
    snprintf(sc->self_folder, sizeof sc->self_folder, "%s", l->items[hit].folder);
    memmove(&l->items[hit], &l->items[hit + 1], (size_t)(l->count - hit - 1) * sizeof l->items[0]);
    l->count--;
    sc->total--;
    sc->next = l->count;
    sc->generation++;
}

int nm_scan_begin(nm_scan_t *sc, nm_list_t *list, int show_slot1)
{
    return nm_scan_begin2(sc, list, show_slot1 ? NM_SCAN_SLOT1 : 0);
}

int nm_scan_begin2(nm_scan_t *sc, nm_list_t *list, int flags)
{
    DIR d;
    FILINFO fi;
    static char ini_buf[SMALL_MAX];
    UINT got;
    int show_slot1 = (flags & NM_SCAN_SLOT1) != 0;
    memset(sc, 0, sizeof *sc);
    sc->list = list;
    sc->show_slot1 = show_slot1;
    sc->toolbox = (flags & NM_SCAN_TOOLBOX) != 0;
    nm_ini_defaults(&sc->ini);
    nm_list_init(list);
    if (f_opendir(&d, "0:/") != FR_OK) { sc->state = NM_SCAN_ABORTED; return -1; }
    for (;;) {
        fi.fname[0] = 0;
        if (f_readdir(&d, &fi) != FR_OK) { f_closedir(&d); sc->state = NM_SCAN_ABORTED; return -1; }
        if (!fi.fname[0]) break;
        if (!(fi.fattrib & AM_DIR) || (fi.fattrib & (AM_HID | AM_SYS)) || fi.fname[0] == '.') continue;
        {
            unsigned n = nm_slot_number(fi.fname);
            char err[8];
            if (n) {
                if (n == 1 && sc->toolbox && !sc->slot1[0] && strlen(fi.fname) <= NM_FOLDER_MAX)
                    snprintf(sc->slot1, sizeof sc->slot1, "%s", fi.fname);  /* the first, as b4_card.rs takes it */
                if (n == 1 && !show_slot1) continue;            /* folder 01 is this menu (GDmenu for the Toolbox) */
            } else if (ng_path_ok(fi.fname, err, sizeof err)) {
                continue;                                       /* not a name the firmware can be given */
            } else if (ieq(fi.fname, "NETGD")) {
                continue;                                       /* /NETGD/TOOLS: the Tools menu's programs, not a game */
            }
            nm_list_add(list, fi.fname, n);
        }
    }
    f_closedir(&d);
    if (read_small("0:/GDEMU.INI", ini_buf, sizeof ini_buf, &got) == 0) {
        sc->have_ini = 1;
        nm_ini_parse(&sc->ini, ini_buf, got);
    }
    if (ngfs_default_image(sc->default_image, sizeof sc->default_image))
        ngfs_norm_path(sc->default_image, sc->default_image, sizeof sc->default_image);
    else
        sc->default_image[0] = 0;
    nm_list_sort(list);
    for (int i = 0; i < list->count; i++)
        if (sc->default_image[0] && ieq(list->items[i].folder, sc->default_image)) list->items[i].flags |= NM_F_DEFAULT;
    if (sc->toolbox && sc->slot1[0]) {                          /* folder 01: an image?  a DC TOOLBOX itself? */
        folder_t f;
        char dir[NG_PATH_BUF];
        snprintf(dir, sizeof dir, "0:/%s", sc->slot1);
        if (list_folder(dir, &f) != 0) sc->slot1_flags = NM_F_TBUNSURE;
        else {
            sc->slot1_image = f.has_gdi || f.has_cdi || f.has_cue;
            sc->slot1_flags = tb_flags(dir, &f);
        }
    }
    sc->total = list->count;
    if (list->count) sc->state = NM_SCAN_RUNNING;
    else scan_done(sc);
    return 0;
}

/* One folder.  0 ok, -1 read error. */
static int scan_folder(nm_scan_t *sc, nm_game_t *g)
{
    static uint8_t buf[SMALL_MAX];
    char dir[NG_PATH_BUF], path[NG_PATH_BUF + 16];
    folder_t f;
    UINT got;
    char title[NM_TITLE_MAX + 1];

    snprintf(dir, sizeof dir, "0:/%s", g->folder);
    if (list_folder(dir, &f) != 0) return -1;
    if (sc->toolbox) g->flags |= (uint8_t)tb_flags(dir, &f);

    g->kind = f.has_gdi ? NM_KIND_GDI : f.has_cdi ? NM_KIND_CDI : f.has_cue ? NM_KIND_CUE : NM_KIND_UNKNOWN;
    if (f.has_gdi || f.has_cdi || f.has_cue) g->state = NM_ST_COMPLETE;
    else if (f.has_ngp || f.has_ckp) g->state = NM_ST_PARTIAL;
    else g->state = NM_ST_EMPTY;

    if (g->state == NM_ST_EMPTY) {
        snprintf(g->title, sizeof g->title, "(empty)");
        return 0;
    }
    if (g->state != NM_ST_COMPLETE) return 0;

    /* the title: GAME.CFG, NAME.TXT, the GDI's IP.BIN, else the folder name (already there) */
    title[0] = 0;
    if (f.has_cfg) {
        snprintf(path, sizeof path, "%s/GAME.CFG", dir);
        if (read_small(path, buf, sizeof buf, &got) == 0) nm_gamecfg_title((const char *)buf, got, title, sizeof title);
    }
    if (!title[0] && f.has_nametxt) {
        snprintf(path, sizeof path, "%s/NAME.TXT", dir);
        if (read_small(path, buf, sizeof buf, &got) == 0) nm_nametxt_title((const char *)buf, got, title, sizeof title);
    }
    if (!title[0] && f.has_gdi) {
        nm_ipinfo_t ip;
        memset(&ip, 0, sizeof ip);
        if (gdi_title(dir, f.gdi, title, sizeof title, &ip) > 0) {          /* R279: the disc fields of that IP.BIN */
            g->disc = ip.disc;
            g->discs = ip.discs;
            snprintf(g->product, sizeof g->product, "%s", ip.product);
        }
    }
    if (title[0]) snprintf(g->title, sizeof g->title, "%s", title);
    return 0;
}

int nm_scan_step(nm_scan_t *sc)
{
    nm_list_t *l = sc->list;
    nm_game_t *g;
    if (sc->state != NM_SCAN_RUNNING) return sc->state == NM_SCAN_ABORTED ? -1 : 0;
    if (sc->next >= l->count) { scan_done(sc); return 0; }
    g = &l->items[sc->next];
    if (scan_folder(sc, g) != 0) {
        g->state = NM_ST_ERROR;
        sc->failed++;
        sc->fail_streak++;
        sc->next++;
        if (sc->fail_streak >= 3) { sc->state = NM_SCAN_ABORTED; return -1; }
    } else {
        sc->fail_streak = 0;
        if (g->state == NM_ST_EMPTY && !g->number) {            /* a named folder without an image is not a game */
            memmove(g, g + 1, (size_t)(l->count - sc->next - 1) * sizeof *g);
            l->count--;
            sc->total--;
            sc->generation++;
        } else {
            sc->next++;
        }
    }
    if (sc->next >= l->count) scan_done(sc);
    return sc->state == NM_SCAN_RUNNING ? 1 : 0;
}
