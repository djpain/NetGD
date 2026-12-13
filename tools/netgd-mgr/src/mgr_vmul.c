/* The local VMU backup screen (mgr_vmul.h; LOG R276).  Portable C: the KOS build runs it on the UI thread (mgr_ui_pad),
   the host build from the test route /api/test/vmul.  The screen's state belongs to the thread that runs the pad; the
   rows it shows are published under g_st (vl_publish) for whoever draws a frame. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mgr.h"
#include "mgr_plat.h"
#include "mgr_sdutil.h"
#include "mgr_vmuplat.h"
#include "mgr_vmul.h"
#include "ng_btnguard.h"
#include "ngfs.h"
#include "crc32.h"
#include "vmuapi.h"
#include "vmucore.h"

#define ROWS 15                                 /* rows 0..14; 15..17 stay the heartbeat, network and VMU rows */
#define NSLOT 8
#define VL_PAD_BITS (MGR_BTN_A | MGR_BTN_B | MGR_BTN_START | MGR_BTN_X | MGR_BTN_Y | MGR_BTN_UP | MGR_BTN_DOWN | MGR_BTN_LEFT | MGR_BTN_RIGHT)

enum { M_RESTORE = 0, M_RETRY, M_PUTBACK };    /* what a confirmed VMU write does */

typedef struct {
    char name[13];                              /* "A1_00007.BIN" */
    char slot[3];                               /* "A1" */
    unsigned seq;
    int pre;                                    /* a pre-restore backup ("A1R00008.BIN") */
    uint16_t fdate, ftime;
    uint32_t size;
    int ok;                                     /* 1 the size, the root block and vc_check are right; 0 not */
    int files, freeb;
} bk_t;

typedef struct {
    int slot, readable, formatted, files, freeb, same;
} tgt_t;

static struct {
    int state, cursor, top;
    int nvmu, vmu[NSLOT];                       /* the "back up VMU xx" items: the slots holding a VMU */
    bk_t bk[MGR_VMUL_MAX];
    int nbk, total;                             /* listed, counted */
    unsigned next_seq;
    uint64_t sd_free;
    int sd_free_known;
    /* restore */
    int sel;                                    /* the backup (index in bk) */
    char sel_name[13];
    int bk_files, bk_free;
    uint8_t bk_stamp[8];
    tgt_t tgt[NSLOT];
    int ntgt, tcur;
    int target;                                 /* the slot */
    uint32_t conf_crc;                          /* the target's CRC read before the confirmation (the commit's guard) */
    int unreadable;                             /* the target could not be read (the second confirmation) */
    int cur_files, cur_free, cur_formatted, cur_problems, same, changed;
    int mode, fail_mode;
    int pre_done;
    char pre_name[13], last_file[13];
    int blocks;
    /* text */
    char head[MGR_UI_COLS + 1], lines[6][MGR_UI_COLS + 1], note[MGR_UI_COLS + 1], err[64];
    char busy[MGR_UI_COLS + 1];
    int permille;
    /* the pad */
    ng_btnguard_t g[9];
    uint32_t prev;                              /* the levels of the last look (edges) */
    uint32_t hold_since, hold_ms, hold_btn;
    int holding;                                /* hold_since is set (it may be 0: the clock reads 0 too) */
    int need_release, fired;
    uint32_t rep_btn, rep_next;                 /* UP / DOWN pressed on a list, held: moves again at rep_next */
    /* the SD session */
    int armed_here, from_idle, wrote, dirty;
    uint32_t last_ka, last_poll, last_frame, last_draw;
} V;

static uint8_t s_img[VMU_IMAGE_SIZE] __attribute__((aligned(32)));     /* the target as read (the pre-restore image) */
static uint8_t s_bk[VMU_IMAGE_SIZE] __attribute__((aligned(32)));      /* the backup being restored */
static uint8_t s_tmp[VMU_IMAGE_SIZE] __attribute__((aligned(32)));     /* re-reads, list info */
static vc_entry_t s_list[VMU_MAX_FILES];
static vc_problem_t s_probs[8];
static FIL s_fil;

/* published under g_st */
static int s_active, s_inflight, s_closed_redraw;
static char s_rows[ROWS][MGR_UI_COLS + 1];

static const char *const s_names[VL_N] = { "off", "UNAVAILABLE", "LIST", "WORKING", "DONE", "ERROR", "TARGET", "UNREADABLE",
                                           "CONFIRM", "SAME", "FAILED" };

const char *mgr_vmul_state_name(int st) { return st >= 0 && st < VL_N ? s_names[st] : "?"; }

int mgr_vmul_decide(int approval_pending, int job_busy, int pc_requests, int leaving)
{
    if (leaving) return VL_OPEN_LEAVING;
    if (approval_pending) return VL_OPEN_PROMPT;
    if (job_busy) return VL_OPEN_JOB;
    if (pc_requests) return VL_OPEN_PC;
    return VL_OPEN_OK;
}

int mgr_vmul_active(void)
{
    int a;
    lock_st();
    a = s_active;
    unlock_st();
    return a;
}

int mgr_vmul_state(void) { return V.state; }

static void slot_name(int s, char *out) { out[0] = (char)('A' + s / 2); out[1] = (char)('1' + s % 2); out[2] = 0; }

/* ------------------------------------------------------------------ the rows */

static void row(char r[ROWS][MGR_UI_COLS + 1], int i, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void row(char r[ROWS][MGR_UI_COLS + 1], int i, const char *fmt, ...)
{
    va_list ap;
    char t[128];
    va_start(ap, fmt);
    vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    snprintf(r[i], MGR_UI_COLS + 1, "%.50s", t);
}

static void hold_row(char r[ROWS][MGR_UI_COLS + 1])
{
    uint32_t ms = V.hold_ms > MGR_VMUL_HOLD_MS ? MGR_VMUL_HOLD_MS : V.hold_ms;
    row(r, 12, "hold %c: %u.%u / 2.0 s", V.hold_btn == MGR_BTN_X ? 'X' : 'A', (unsigned)(ms / 1000u), (unsigned)(ms % 1000u / 100u));
}

static void list_item(int i, char *out, size_t n)
{
    char sl[3];
    out[0] = 0;
    if (i < 0) return;
    if (i < V.nvmu) {
        slot_name(V.vmu[i], sl);
        snprintf(out, n, "Back up VMU %s", sl);
        return;
    }
    i -= V.nvmu;
    if (i >= V.nbk) return;
    {
        const bk_t *b = &V.bk[i];
        char date[24];
        snprintf(date, sizeof date, "%04u-%02u-%02u %02u:%02u", 1980u + (b->fdate >> 9), (b->fdate >> 5) & 15u, b->fdate & 31u,
                 (unsigned)(b->ftime >> 11), (b->ftime >> 5) & 63u);
        if (b->ok) snprintf(out, n, "%05u%c %s %s %3d files %3d free", b->seq, b->pre ? 'R' : ' ', date, b->slot, b->files, b->freeb);
        else snprintf(out, n, "%05u%c %s %s cannot be used", b->seq, b->pre ? 'R' : ' ', date, b->slot);
    }
}

static int nitems(void) { return V.nvmu + V.nbk; }

static void vl_publish(void)
{
    char r[ROWS][MGR_UI_COLS + 1];
    char sl[3];
    memset(r, 0, sizeof r);
    row(r, 0, "%s: %s", MGR_VMUL_TAG, s_names[V.state]);
    switch (V.state) {
    case VL_LIST: {
        int n = nitems();
        if (V.sd_free_known) row(r, 1, "%d backups in %s  SD free %u MiB", V.total, MGR_VMUL_DIR, (unsigned)(V.sd_free >> 20));
        else row(r, 1, "%d backups in %s", V.total, MGR_VMUL_DIR);
        if (V.cursor < V.top) V.top = V.cursor;
        if (V.cursor >= V.top + MGR_VMUL_LIST_ROWS) V.top = V.cursor - MGR_VMUL_LIST_ROWS + 1;
        if (!n) row(r, 2, "No VMU plugged in and no backups yet.");
        for (int k = 0; k < MGR_VMUL_LIST_ROWS && V.top + k < n; k++) {
            char it[64];
            list_item(V.top + k, it, sizeof it);
            row(r, 2 + k, "%c %s", V.top + k == V.cursor ? '>' : ' ', it);
        }
        if (V.total > MGR_VMUL_WARN) row(r, 11, "More than %d backups: delete old ones on a PC", MGR_VMUL_WARN);
        if (n) row(r, 12, "%d of %d", V.cursor + 1, n);
        row(r, 13, "A: choose   B: close   UP/DOWN: move");
        break;
    }
    case VL_BUSY:
        row(r, 1, "%s", V.busy);
        row(r, 2, "%d%%", V.permille / 10);
        row(r, 3, "%s", V.lines[0]);
        row(r, 12, "progress %d / 1000", V.permille);
        break;
    case VL_TARGET:
        row(r, 1, "Restore %s (%d files) to:", V.sel_name, V.bk_files);
        if (!V.ntgt) row(r, 2, "No VMU plugged in: plug one in and press A.");
        for (int k = 0; k < V.ntgt && k < 8; k++) {
            const tgt_t *t = &V.tgt[k];
            slot_name(t->slot, sl);
            if (!t->readable) row(r, 2 + k, "%c VMU %s  cannot be read", k == V.tcur ? '>' : ' ', sl);
            else if (!t->formatted) row(r, 2 + k, "%c VMU %s  not formatted", k == V.tcur ? '>' : ' ', sl);
            else row(r, 2 + k, "%c VMU %s  %3d files %3d free  %s", k == V.tcur ? '>' : ' ', sl, t->files, t->freeb,
                     t->same ? "same VMU" : "other VMU");
        }
        row(r, 13, "A: choose   B: back   UP/DOWN: move");
        break;
    case VL_CONFIRM:
        slot_name(V.target, sl);
        if (V.mode == M_PUTBACK) row(r, 1, "Put %s back on VMU %s?", V.pre_name, sl);
        else if (V.mode == M_RETRY) row(r, 1, "Write %s to VMU %s again?", V.sel_name, sl);
        else row(r, 1, "Restore %s to VMU %s?", V.sel_name, sl);
        if (V.unreadable) {
            row(r, 2, "VMU %s cannot be read: what changes is unknown", sl);
            row(r, 3, "No pre-restore backup can be made of it.");
        } else {
            row(r, 2, "VMU %s now: %d files, %d free", sl, V.cur_files, V.cur_free);
            row(r, 3, "Backup: %d files, %d free", V.bk_files, V.bk_free);
            row(r, 4, "%s", !V.cur_formatted ? "The VMU is not formatted now" : V.same ? "Same VMU (same format date)"
                                                                               : "ANOTHER VMU (other format date)");
            row(r, 5, "%d blocks change", V.changed);
            if (V.mode == M_RESTORE) row(r, 6, "A pre-restore backup is saved first.");
            /* the VMU now fails the check: its pre-restore backup is never restored from the list (R276 addendum) */
            if (V.mode == M_RESTORE && (!V.cur_formatted || V.cur_problems)) row(r, 7, "It fails the check: undo only on a failure (X)");
        }
        hold_row(r);
        row(r, 13, "hold A 2 s: write   B: back");
        break;
    case VL_UNREAD:
        slot_name(V.target, sl);
        row(r, 1, "VMU %s cannot be read", sl);
        row(r, 2, "No pre-restore backup can be made of it.");
        row(r, 3, "The write still has to read it first.");
        hold_row(r);
        row(r, 13, "hold A 2 s: go on   B: back");
        break;
    case VL_FAIL:
        row(r, 1, "%s", V.head);
        for (int k = 0; k < 6; k++) row(r, 2 + k, "%s", V.lines[k]);
        hold_row(r);
        row(r, 13, "%s", V.pre_done ? "hold A 2 s: retry   hold X 2 s: put back   B: back" : "hold A 2 s: retry   B: back");
        break;
    case VL_UNAVAIL:
        row(r, 1, "%s", V.head);
        for (int k = 0; k < 6; k++) row(r, 2 + k, "%s", V.lines[k]);
        row(r, 13, "B: close");
        break;
    default:                                    /* DONE, ERROR, SAME */
        row(r, 1, "%s", V.head);
        for (int k = 0; k < 6; k++) row(r, 2 + k, "%s", V.lines[k]);
        row(r, 13, "A: back to the list");
        break;
    }
    row(r, 14, "%s", V.note);
    lock_st();
    memcpy(s_rows, r, sizeof s_rows);
    unlock_st();
}

static void guards_reset(void);

/* the end of long work: every button must be seen released again (the review, R276 addendum: a button held through
   the work never acts on the next screen) */
static void after_busy(void)
{
    if (V.state == VL_BUSY) guards_reset();
}

/* a message screen: the head and up to 6 lines (the text broken at blanks) */
static void vl_message(int st, const char *head, const char *text)
{
    char w[6][MGR_UI_COLS + 1];
    after_busy();
    V.state = st;
    snprintf(V.head, sizeof V.head, "%.50s", head);
    mgr_ui_wrap(text ? text : "", w, 6);
    memcpy(V.lines, w, sizeof w);
    V.need_release = 1;
    V.hold_since = V.hold_ms = 0;
    V.holding = 0;
    V.fired = 0;
    vl_publish();
}

static void vl_state(int st)
{
    after_busy();
    V.state = st;
    V.need_release = 1;
    V.hold_since = V.hold_ms = 0;
    V.holding = 0;
    V.fired = 0;
    vl_publish();
}

/* progress of long work: the frame is drawn from here (the UI thread is busy with the work) */
static void vl_busy(const char *what, const char *line, int permille)
{
    uint32_t t = mgr_ms();
    if (V.state != VL_BUSY || (what != V.busy && strcmp(V.busy, what))) {
        if (what != V.busy) snprintf(V.busy, sizeof V.busy, "%.50s", what);
        V.lines[0][0] = 0;
        V.state = VL_BUSY;
        V.last_draw = t - 1000u;
    }
    if (line && line != V.lines[0] && strcmp(V.lines[0], line)) {
        snprintf(V.lines[0], sizeof V.lines[0], "%.50s", line);
        V.last_draw = t - 1000u;
    }
    V.permille = permille < 0 ? 0 : permille > 1000 ? 1000 : permille;
    mgr_hb(HB_UI, 'v');
    if (t - V.last_draw >= 200u || permille >= 1000) {
        V.last_draw = t;
        vl_publish();
        mgr_ui_render();
    }
}

static void vmu_cb(int done, int total, void *ctx)
{
    (void)ctx;
    vl_busy(V.busy, V.lines[0], total > 0 ? done * 1000 / total : 0);
}

/* ------------------------------------------------------------------ VMU images */

/* files, free blocks, formatted, problems (vmucore's work areas: the store's lock) */
static void img_info(const uint8_t *img, int *formatted, int *files, int *freeb, int *problems)
{
    vmuapi_core_lock();
    *formatted = vc_root_ok(img);
    *files = *formatted ? vc_list(img, s_list, VMU_MAX_FILES) : 0;
    if (*files > VMU_MAX_FILES) *files = VMU_MAX_FILES;
    *freeb = *formatted ? vc_free_count(img) : 0;
    if (problems) *problems = vc_check(img, s_probs, 8);
    vmuapi_core_unlock();
}

static void img_stamp(const uint8_t *img, uint8_t out[8])
{
    vc_root_t r;
    vmuapi_core_lock();
    vc_get_root(img, &r);
    vmuapi_core_unlock();
    if (r.formatted) memcpy(out, r.timestamp, 8);
    else memset(out, 0, 8);
}

static int changed_blocks(const uint8_t *a, const uint8_t *b)
{
    int n = 0;
    for (int k = 0; k < VMU_BLOCK_COUNT; k++)
        if (memcmp(a + k * VMU_BLOCK_SIZE, b + k * VMU_BLOCK_SIZE, VMU_BLOCK_SIZE)) n++;
    return n;
}

/* the "vmu" event of a slot (as mgr_vmu.c sends it): the PC sees the new version once it may ask again */
static void vmu_event(int s)
{
    char f[96];
    int present = 0, have = 0;
    uint32_t crc = 0;
    vmuplat_state(s, &present, &have, &crc);
    if (have) snprintf(f, sizeof f, "\"slot\":\"%s\",\"present\":%s,\"etag\":\"%08x\"", vmuapi_slot_name(s), present ? "true" : "false", (unsigned)crc);
    else snprintf(f, sizeof f, "\"slot\":\"%s\",\"present\":%s,\"etag\":null", vmuapi_slot_name(s), present ? "true" : "false");
    mgr_event("vmu", f);
}

/* ------------------------------------------------------------------ the SD card (g_sd held) */

/* the SD write session as the PC's first request and "back" get it: armed (INFO asked first), or armed now (the 52 00
   gate, VERSION caps bit 5, device 1, the mount, the guard: mgr_session_arm).  0 ok, else why */
static int vl_arm(char *why, size_t n)
{
    mgr_resp_t rs;
    int st = mgr_session_state();
    if (st == SES_ARMED && mgr_session_alive()) return 0;
    st = mgr_session_state();
    rs_init(&rs);
    if (mgr_session_arm(&rs) != 0) {
        char code[32] = "", msg[128] = "";
        rs_finish(&rs);
        if (rs.body.p) {
            jr_str(rs.body.p, rs.body.len, "error", code, sizeof code);
            jr_str(rs.body.p, rs.body.len, "message", msg, sizeof msg);
        }
        rs_free(&rs);
        if (!strcmp(code, "no_sdw")) snprintf(why, n, "No SD write session: %s", msg[0] ? msg : "not NetGD b4");
        else snprintf(why, n, "The SD card could not be opened (%s): %s", code[0] ? code : "?", msg);
        return -1;
    }
    rs_free(&rs);
    if (!V.armed_here) {
        V.armed_here = 1;
        V.from_idle = st == SES_IDLE;
    }
    return 0;
}

/* "A1_00007.BIN" / "A1R00008.BIN" -> slot, seq, pre; 0 = not a backup name */
static int parse_name(const char *n, char *slot, unsigned *seq, int *pre)
{
    unsigned v = 0;
    char c0, c1;
    if (strlen(n) != 12) return 0;
    c0 = n[0] >= 'a' ? (char)(n[0] - 32) : n[0];
    c1 = n[1];
    if (c0 < 'A' || c0 > 'D' || (c1 != '1' && c1 != '2')) return 0;
    if (n[2] != '_' && n[2] != 'R' && n[2] != 'r') return 0;
    for (int i = 3; i < 8; i++) {
        if (n[i] < '0' || n[i] > '9') return 0;
        v = v * 10u + (unsigned)(n[i] - '0');
    }
    if (n[8] != '.' || (n[9] | 32) != 'b' || (n[10] | 32) != 'i' || (n[11] | 32) != 'n') return 0;
    slot[0] = c0;
    slot[1] = c1;
    slot[2] = 0;
    *seq = v;
    *pre = n[2] != '_';
    return 1;
}

static int bk_cmp(const void *a, const void *b)
{
    const bk_t *x = (const bk_t *)a, *y = (const bk_t *)b;
    return x->seq < y->seq ? 1 : x->seq > y->seq ? -1 : strcmp(x->name, y->name);
}

/* a backup's file count and free blocks: the root, FAT and directory blocks (241..255) of the file, unless the root
   puts them elsewhere (then all of it) */
static void bk_info(bk_t *b)
{
    char fat[NG_PATH_BUF];
    UINT got = 0;
    int formatted, problems = 0;
    vc_root_t r;
    b->ok = 0;
    b->files = b->freeb = 0;
    if (b->size != VMU_IMAGE_SIZE) return;
    snprintf(fat, sizeof fat, "0:%s/%s", MGR_VMUL_DIR, b->name);
    if (f_open(&s_fil, fat, FA_READ) != FR_OK) return;
    memset(s_tmp, 0, sizeof s_tmp);
    if (f_lseek(&s_fil, 241u * VMU_BLOCK_SIZE) != FR_OK || f_read(&s_fil, s_tmp + 241 * VMU_BLOCK_SIZE, 15 * VMU_BLOCK_SIZE, &got) != FR_OK ||
        got != 15 * VMU_BLOCK_SIZE) { f_close(&s_fil); return; }
    vmuapi_core_lock();
    vc_get_root(s_tmp, &r);
    vmuapi_core_unlock();
    if (!r.formatted || r.fat_block < 241 || r.dir_block > 255 || r.dir_block < 241 || r.dir_block + 1 < 241 + r.dir_size) {
        if (f_lseek(&s_fil, 0) != FR_OK || f_read(&s_fil, s_tmp, VMU_IMAGE_SIZE, &got) != FR_OK || got != VMU_IMAGE_SIZE) {
            f_close(&s_fil);
            return;
        }
    }
    f_close(&s_fil);
    img_info(s_tmp, &formatted, &b->files, &b->freeb, &problems);
    b->ok = formatted && problems == 0;
}

/* the list of /NETGD/VMU and the next sequence number; info: also each backup's file count and free blocks (reads 15
   blocks of every file), else only the names (before a write: the sequence; the list is read again afterwards) */
static void vl_scan(int info)
{
    DIR d;
    FILINFO fno;
    unsigned maxseq = 0;
    int nb = 0, total = 0;
    uint64_t fr = 0, tot = 0;
    uint32_t cb = 0;
    char fat[NG_PATH_BUF];
    snprintf(fat, sizeof fat, "0:%s", MGR_VMUL_DIR);
    if (f_opendir(&d, fat) == FR_OK) {
        for (;;) {
            char sl[3];
            unsigned seq;
            int pre;
            fno.fname[0] = 0;                   /* FatFs R0.15b leaves it at the end (ngfs.c rd) */
            if (f_readdir(&d, &fno) != FR_OK || !fno.fname[0]) break;
            if (fno.fattrib & AM_DIR) continue;
            if (!parse_name(fno.fname, sl, &seq, &pre)) continue;
            total++;
            if (seq > maxseq) maxseq = seq;
            {
                /* more than MGR_VMUL_MAX: the newest are kept (the one with the lowest sequence gives way) */
                bk_t *b = NULL;
                if (nb < MGR_VMUL_MAX) b = &V.bk[nb++];
                else {
                    int lo = 0;
                    for (int i = 1; i < nb; i++) if (V.bk[i].seq < V.bk[lo].seq) lo = i;
                    if (V.bk[lo].seq < seq) b = &V.bk[lo];
                }
                if (!b) continue;
                memset(b, 0, sizeof *b);
                snprintf(b->name, sizeof b->name, "%s", fno.fname);
                memcpy(b->slot, sl, 3);
                b->seq = seq;
                b->pre = pre;
                b->fdate = fno.fdate;
                b->ftime = fno.ftime;
                b->size = (uint32_t)fno.fsize;
            }
        }
        f_closedir(&d);
    }
    qsort(V.bk, (size_t)nb, sizeof V.bk[0], bk_cmp);
    for (int i = 0; i < nb && info; i++) {
        bk_info(&V.bk[i]);
        if (nb > 8) vl_busy("Reading the backup list ...", NULL, (i + 1) * 1000 / nb);
    }
    V.nbk = nb;
    V.total = total;
    V.next_seq = maxseq + 1;
    V.sd_free_known = ngfs_statfs(&fr, &tot, &cb) == 0;
    V.sd_free = fr;
    V.dirty = !info;
}

static void vl_vmus(void)
{
    V.nvmu = 0;
    for (int s = 0; s < NSLOT; s++) {
        int present = 0, have = 0;
        uint32_t crc;
        vmuplat_state(s, &present, &have, &crc);
        if (present) V.vmu[V.nvmu++] = s;
    }
}

/* what an item is, for finding it again in a list read anew: the VMU slot's item, or the backup's file name (not the row's
   text: a list read names-only before a write, vl_scan(0), shows "cannot be used" for what the full read shows as files) */
static void item_key(int i, char *out, size_t n)
{
    out[0] = 0;
    if (i < 0) return;
    if (i < V.nvmu) snprintf(out, n, "vmu %d", V.vmu[i]);
    else if (i - V.nvmu < V.nbk) snprintf(out, n, "bk %s", V.bk[i - V.nvmu].name);
}

/* the list again (after a write or on the way back to it); the cursor stays on the same item if it can */
static void vl_list(int rescan)
{
    char keep[64];
    item_key(V.cursor, keep, sizeof keep);
    vl_vmus();
    if (rescan || V.dirty) {
        char why[96];
        lock_sd();
        if (vl_arm(why, sizeof why) == 0) vl_scan(1);
        else snprintf(V.note, sizeof V.note, "%.50s", why);
        unlock_sd();
    }
    if (V.cursor >= nitems()) V.cursor = nitems() ? nitems() - 1 : 0;
    for (int i = 0; keep[0] && i < nitems(); i++) {
        char it[64];
        item_key(i, it, sizeof it);
        if (!strcmp(it, keep)) { V.cursor = i; break; }
    }
    vl_state(VL_LIST);
}

/* Write a backup file: ~NGTMP.$$$ in /NETGD/VMU, read back (NetGD's VERIFY when it is one run, else over G1) and its
   size and CRC compared, then renamed to `name`.  The same guard and session rules as a PUT (sd_guard, the tmp, the
   rename, mgr_session_note_write before the first write).  g_sd held, armed.  0 ok, else why */
static int vl_write(const char *name, const uint8_t *img, char *why, size_t wn)
{
    char norm[NG_PATH_BUF], fat[NG_PATH_BUF], tmp[NG_PATH_BUF], dirfat[NG_PATH_BUF];
    const char *reason = NULL;
    FILINFO fno;
    FRESULT r;
    UINT bw;
    uint32_t want = ng_crc32(0, img, VMU_IMAGE_SIZE), size = 0, crc = 0;
    uint64_t fr = 0, tot = 0;
    uint32_t cb = 0;
    int by_fw = 0, k, e;
    snprintf(norm, sizeof norm, "%s/%s", MGR_VMUL_DIR, name);
    if (mgr_guard_check(MGR_VMUL_DIR, GUARD_WRITE, &reason) != GUARD_OK || mgr_guard_check(norm, GUARD_WRITE, &reason) != GUARD_OK ||
        mgr_guard_in_busy_folder(norm)) {
        snprintf(why, wn, "%s is protected (%s)", MGR_VMUL_DIR, reason ? reason : "busy");
        return -1;
    }
    mgr_path_fat(norm, fat, sizeof fat);
    mgr_path_fat(MGR_VMUL_DIR, dirfat, sizeof dirfat);
    snprintf(tmp, sizeof tmp, "%s/%s", dirfat, MGR_TMP_NAME);
    if (ngfs_statfs(&fr, &tot, &cb) == 0 && fr < (uint64_t)VMU_IMAGE_SIZE + 2u * cb + 4096u) {
        snprintf(why, wn, "The SD card is full");
        return -1;
    }
    if (f_stat(fat, &fno) == FR_OK) {           /* the sequence is past every name: a file made meanwhile */
        snprintf(why, wn, "%s exists already", name);
        return -1;
    }
    k = sd_kind(MGR_VMUL_DIR, &fno);
    if (k == 2) { snprintf(why, wn, "%s is a file", MGR_VMUL_DIR); return -1; }
    if (k != 1) {
        mgr_session_note_write();
        V.wrote = 1;
        r = (FRESULT)ngfs_mkdir_p(dirfat);
        if (r != FR_OK) { snprintf(why, wn, "Cannot make %s (FatFs %d)", MGR_VMUL_DIR, (int)r); return -1; }
    }
    mgr_sd_drop_in(MGR_VMUL_DIR);               /* a PC upload into this folder held its tmp: it goes */
    mgr_session_note_write();
    V.wrote = 1;
    V.dirty = 1;
    if (f_stat(tmp, &fno) == FR_OK) sd_unlink_file(tmp);
    r = f_open(&s_fil, tmp, FA_CREATE_ALWAYS | FA_WRITE);
    if (r != FR_OK) { snprintf(why, wn, "Cannot create the file (FatFs %d)", (int)r); return -1; }
    for (uint32_t off = 0; off < VMU_IMAGE_SIZE; off += 16384u) {
        r = f_write(&s_fil, img + off, 16384u, &bw);
        if (r == FR_OK && bw != 16384u) r = FR_DENIED;
        if (r != FR_OK) break;
        vl_busy(V.busy, V.lines[0], (int)((off + 16384u) * 800u / VMU_IMAGE_SIZE));
    }
    if (r == FR_OK) r = f_sync(&s_fil);
    f_close(&s_fil);
    if (r != FR_OK) {
        sd_unlink_file(tmp);
        snprintf(why, wn, "SD write failed (FatFs %d)", (int)r);
        return -1;
    }
    vl_busy(V.busy, "Reading it back ...", 850);
    e = sd_file_crc(tmp, &size, &crc, &by_fw, NULL, 0);
    if (e != NG_OK || size != VMU_IMAGE_SIZE || crc != want) {
        sd_unlink_file(tmp);
        if (e != NG_OK) snprintf(why, wn, "The file could not be read back (%d)", e);
        else snprintf(why, wn, "The file read back differs (CRC %08X, not %08X)", (unsigned)crc, (unsigned)want);
        return -1;
    }
    r = f_rename(tmp, fat);
    if (r != FR_OK) {
        sd_unlink_file(tmp);
        snprintf(why, wn, "Rename failed (FatFs %d)", (int)r);
        return -1;
    }
    if (f_stat(fat, &fno) != FR_OK || fno.fsize != VMU_IMAGE_SIZE) {
        snprintf(why, wn, "%s is not there after the rename", name);
        return -1;
    }
    if (mgr_session_check() != 0) {             /* INFO now: NetGD saw no card error behind the writes */
        snprintf(why, wn, mgr_session_card_error() ? "SD card write error: the backup may not be on the card"
                                                   : "The SD session was lost: the backup may not be on the card");
        return -1;
    }
    sd_cache();
    vl_busy(V.busy, V.lines[0], 1000);
    mgr_log("vmu local: %s written (CRC %08X, %s)", norm, (unsigned)want, by_fw ? "VERIFY" : "read back");
    return 0;
}

/* a new backup name of slot s: "A1_00007.BIN" (pre = 0) or "A1R00007.BIN"; -1 when the sequence is used up */
static int new_name(int s, int pre, char *out, size_t n)
{
    char sl[3];
    if (V.next_seq > MGR_VMUL_SEQ_MAX) return -1;
    slot_name(s, sl);
    snprintf(out, n, "%s%c%05u.BIN", sl, pre ? 'R' : '_', V.next_seq);
    return 0;
}

/* ------------------------------------------------------------------ backup */

static void do_backup(int s)
{
    char sl[3], why[112], name[13], t[160];
    uint32_t crc = 0;
    int r, formatted, files, freeb, problems = 0;
    slot_name(s, sl);
    snprintf(t, sizeof t, "Reading VMU %s ...", sl);
    vl_busy(t, "Do not remove the VMU.", 0);
    r = vmuplat_read(s, s_img, &crc, vmu_cb, NULL);
    if (r != 200) {
        snprintf(t, sizeof t, r == 404 ? "There is no VMU in %s. Nothing was saved." : "VMU %s cannot be read. Nothing was saved.", sl);
        vl_message(VL_ERROR, "Backup failed", t);
        return;
    }
    img_info(s_img, &formatted, &files, &freeb, &problems);
    lock_sd();
    if (vl_arm(why, sizeof why) != 0) {
        unlock_sd();
        vl_message(VL_ERROR, "Backup failed", why);
        return;
    }
    vl_scan(0);                                 /* the sequence from the card as it is now */
    if (new_name(s, 0, name, sizeof name)) {
        unlock_sd();
        vl_message(VL_ERROR, "Backup failed", "The sequence numbers are used up (99999): move the backups off the card.");
        return;
    }
    snprintf(t, sizeof t, "Saving %s ...", name);
    vl_busy(t, "Do not remove the SD card.", 0);
    r = vl_write(name, s_img, why, sizeof why);
    if (r == 0) {
        V.next_seq++;
        vl_scan(1);
    }
    unlock_sd();
    if (r) {
        snprintf(t, sizeof t, "%s. VMU %s was only read.", why, sl);
        vl_message(VL_ERROR, "Backup failed", t);
        return;
    }
    snprintf(V.last_file, sizeof V.last_file, "%s", name);
    /* review (R276 addendum): an image that fails the check is kept, but this screen never restores it (a broken file
       cannot be told from it without a checksum of its own): said here, not found out at restore time */
    if (formatted && problems)
        snprintf(t, sizeof t, "VMU %s fails the VMU consistency check (%d problems).  Saved as it is, but this backup cannot be restored here.", sl, problems);
    else if (formatted) snprintf(t, sizeof t, "VMU %s: %d files, %d free blocks.  Written, read back and compared (CRC %08X).", sl, files, freeb,
                                 (unsigned)ng_crc32(0, s_img, VMU_IMAGE_SIZE));
    else snprintf(t, sizeof t, "VMU %s is not formatted.  Saved as it is, but this backup cannot be restored here.", sl);
    {
        char head[64];
        snprintf(head, sizeof head, formatted && !problems ? "Saved %s" : "Saved %s (not restorable)", name);
        vl_message(VL_DONE, head, t);
    }
}

/* ------------------------------------------------------------------ restore */

static void choose_backup(int i)
{
    bk_t *b = &V.bk[i];
    char why[112], t[160], fat[NG_PATH_BUF];
    UINT got = 0;
    FILINFO fno;
    int formatted, problems = 0, ok;
    V.sel = i;
    snprintf(V.sel_name, sizeof V.sel_name, "%s", b->name);
    snprintf(t, sizeof t, "Checking %s ...", b->name);
    vl_busy(t, NULL, 0);
    lock_sd();
    if (vl_arm(why, sizeof why) != 0) {
        unlock_sd();
        vl_message(VL_ERROR, "Cannot restore", why);
        return;
    }
    snprintf(fat, sizeof fat, "0:%s/%s", MGR_VMUL_DIR, b->name);
    ok = f_stat(fat, &fno) == FR_OK && fno.fsize == VMU_IMAGE_SIZE && f_open(&s_fil, fat, FA_READ) == FR_OK;
    if (ok) {
        ok = f_read(&s_fil, s_bk, VMU_IMAGE_SIZE, &got) == FR_OK && got == VMU_IMAGE_SIZE;
        f_close(&s_fil);
    }
    unlock_sd();
    if (!ok) {
        snprintf(t, sizeof t, "%s is not a %u-byte VMU image (or cannot be read): it is not restored.", b->name, (unsigned)VMU_IMAGE_SIZE);
        vl_message(VL_ERROR, "Cannot restore", t);
        return;
    }
    img_info(s_bk, &formatted, &V.bk_files, &V.bk_free, &problems);
    if (!formatted || problems) {
        if (!formatted) snprintf(t, sizeof t, "%s has no valid root block (not a formatted VMU): it is not restored.", b->name);
        else snprintf(t, sizeof t, "%s fails the VMU consistency check (%d problems): it is not restored.", b->name, problems);
        vl_message(VL_ERROR, "Cannot restore", t);
        return;
    }
    img_stamp(s_bk, V.bk_stamp);
    /* the slots to choose from, with what the VMU in each holds (the copy in RAM, read now if it was not) */
    V.ntgt = 0;
    vl_vmus();
    for (int k = 0; k < V.nvmu; k++) {
        tgt_t *tg = &V.tgt[V.ntgt++];
        vmuapi_slot_t si;
        char sl[3];
        uint8_t st[8];
        int fm = 0;
        memset(tg, 0, sizeof *tg);
        tg->slot = V.vmu[k];
        slot_name(tg->slot, sl);
        snprintf(t, sizeof t, "Reading VMU %s ...", sl);
        vl_busy(t, NULL, k * 1000 / V.nvmu);
        memset(&si, 0, sizeof si);
        if (vmuapi_slot(tg->slot, &si, s_tmp) == 0 && si.readable) {
            tg->readable = 1;
            img_info(s_tmp, &fm, &tg->files, &tg->freeb, NULL);
            tg->formatted = fm;
            img_stamp(s_tmp, st);
            tg->same = fm && !memcmp(st, V.bk_stamp, 8);
        }
    }
    V.tcur = 0;
    vl_state(VL_TARGET);
}

static void choose_target(void)
{
    char sl[3], t[160];
    uint32_t crc = 0;
    int r;
    uint8_t st[8];
    if (V.tcur < 0 || V.tcur >= V.ntgt) return;
    V.target = V.tgt[V.tcur].slot;
    slot_name(V.target, sl);
    snprintf(t, sizeof t, "Reading VMU %s ...", sl);
    vl_busy(t, "Do not remove the VMU.", 0);
    V.mode = M_RESTORE;
    V.pre_done = 0;
    V.pre_name[0] = 0;
    r = vmuplat_read(V.target, s_img, &crc, vmu_cb, NULL);
    if (r == 404) {
        snprintf(t, sizeof t, "VMU %s was removed. Nothing was written.", sl);
        vl_message(VL_ERROR, "Cannot restore", t);
        return;
    }
    if (r != 200) {
        V.unreadable = 1;
        vl_state(VL_UNREAD);
        return;
    }
    V.unreadable = 0;
    V.conf_crc = crc;
    if (!memcmp(s_img, s_bk, VMU_IMAGE_SIZE)) {
        snprintf(t, sizeof t, "VMU %s holds exactly what %s holds. Nothing was written.", sl, V.sel_name);
        vl_message(VL_SAME, "Already the same", t);
        return;
    }
    img_info(s_img, &V.cur_formatted, &V.cur_files, &V.cur_free, &V.cur_problems);
    img_stamp(s_img, st);
    V.same = V.cur_formatted && !memcmp(st, V.bk_stamp, 8);
    V.changed = changed_blocks(s_img, s_bk);
    vl_state(VL_CONFIRM);
}

static void vl_fail(int mode, const char *what)
{
    char sl[3], t[200];
    slot_name(V.target, sl);
    V.fail_mode = mode;
    if (V.pre_done) snprintf(t, sizeof t, "VMU %s may be inconsistent now.  Pre-restore backup: %s.  Retry, or put that backup back.", sl, V.pre_name);
    else snprintf(t, sizeof t, "VMU %s may be inconsistent now.  There is no pre-restore backup of it.", sl);
    snprintf(V.err, sizeof V.err, "%.63s", what);
    {
        char head[96];
        snprintf(head, sizeof head, "VMU write failed: %s", what);
        vl_message(VL_FAIL, head, t);
    }
}

/* a retry / put back refused because the slot holds another VMU: the failure screen stays (the same retry and put back
   as before), with the reason, so the VMU that was being written can be plugged back in (review of R276).  Nothing
   was tried: the retry still means the write that failed (fail_mode stays) */
static void vl_refused(int other)
{
    char sl[3], t[240];
    slot_name(V.target, sl);
    snprintf(t, sizeof t, "VMU %s is not the VMU that was being written (%d blocks are neither image). Nothing was written.  "
             "Plug that VMU back in and retry%s.  Another VMU: B, then restore it from the list.", sl, other,
             V.pre_done ? " or put back" : "");
    snprintf(V.err, sizeof V.err, "another VMU in the slot");
    V.note[0] = 0;
    vl_message(VL_FAIL, "Not written: another VMU in the slot", t);
}

/* the confirmed VMU write: mode M_RESTORE (the backup, after the pre-restore backup), M_RETRY (the last write again) or
   M_PUTBACK (the pre-restore backup) */
static void do_write(int mode)
{
    char sl[3], why[112], name[13], t[200];
    const uint8_t *src = mode == M_PUTBACK || (mode == M_RETRY && V.fail_mode == M_PUTBACK) ? s_img : s_bk;
    const char *err = NULL;
    uint32_t base = 0, ncrc = 0, c2 = 0;
    int r, st, blocks = 0, real = mode == M_RETRY ? V.fail_mode : mode;
    slot_name(V.target, sl);
    if (mode == M_RESTORE) {
        if (V.unreadable) {                     /* the second confirmation: one more read (the write needs one) */
            vl_busy("Reading the VMU again ...", NULL, 0);
            r = vmuplat_read(V.target, s_img, &base, vmu_cb, NULL);
            if (r != 200) {
                snprintf(t, sizeof t, "VMU %s %s. Nothing was written: the verified write has to read the VMU first.", sl,
                         r == 404 ? "was removed" : "still cannot be read");
                vl_message(VL_ERROR, "Cannot restore", t);
                return;
            }
            V.unreadable = 0;
            V.conf_crc = base;
            if (!memcmp(s_img, s_bk, VMU_IMAGE_SIZE)) {
                snprintf(t, sizeof t, "VMU %s holds exactly what %s holds. Nothing was written.", sl, V.sel_name);
                vl_message(VL_SAME, "Already the same", t);
                return;
            }
        }
        base = V.conf_crc;
        /* the pre-restore backup of the target, verified, BEFORE anything is written to the VMU */
        lock_sd();
        if (vl_arm(why, sizeof why) != 0) {
            unlock_sd();
            snprintf(t, sizeof t, "No pre-restore backup (%s). Nothing was written to the VMU.", why);
            vl_message(VL_ERROR, "Cannot restore", t);
            return;
        }
        vl_scan(0);
        if (new_name(V.target, 1, name, sizeof name)) {
            unlock_sd();
            vl_message(VL_ERROR, "Cannot restore", "The sequence numbers are used up (99999). Nothing was written to the VMU.");
            return;
        }
        snprintf(t, sizeof t, "Saving the pre-restore backup %s ...", name);
        vl_busy(t, "Do not remove the SD card.", 0);
        r = vl_write(name, s_img, why, sizeof why);
        if (r == 0) V.next_seq++;
        unlock_sd();
        if (r) {
            snprintf(t, sizeof t, "The pre-restore backup failed: %s. Nothing was written to the VMU.", why);
            vl_message(VL_ERROR, "Cannot restore", t);
            return;
        }
        V.pre_done = 1;
        snprintf(V.pre_name, sizeof V.pre_name, "%s", name);
    } else {
        /* after a failure the VMU holds something unknown: read it now, that version guards the write */
        vl_busy("Reading the VMU ...", "Do not remove the VMU.", 0);
        r = vmuplat_read(V.target, s_tmp, &base, vmu_cb, NULL);
        if (r != 200) { vl_fail(real, r == 404 ? "the VMU was removed" : "the VMU cannot be read"); return; }
        /* review (R276 addendum): the VMU must still be the half-written one, block by block the pre-restore image or
           the backup (one torn block allowed, and only one the commit was writing: a block the two images hold alike
           was never written, so differing there means another VMU); another VMU plugged in meanwhile is never written
           without its own pre-restore backup.  The failure screen stays (its retry and put back), so the right VMU can
           be plugged back in; a VMU of its own goes through the list, the slot choice and the confirmation again */
        {
            int other = 0, unwritten = 0;
            for (int k = 0; k < VMU_BLOCK_COUNT; k++) {
                const uint8_t *c = s_tmp + k * VMU_BLOCK_SIZE, *a = s_img + k * VMU_BLOCK_SIZE, *b = s_bk + k * VMU_BLOCK_SIZE;
                if (memcmp(c, a, VMU_BLOCK_SIZE) && memcmp(c, b, VMU_BLOCK_SIZE)) {
                    other++;
                    if (!memcmp(a, b, VMU_BLOCK_SIZE)) unwritten++;
                }
            }
            if (other > 1 || unwritten) {
                vl_refused(other);
                return;
            }
        }
        if (!memcmp(s_tmp, src, VMU_IMAGE_SIZE)) {
            V.blocks = 0;
            snprintf(t, sizeof t, "VMU %s already holds %s. Nothing more was written.", sl, real == M_PUTBACK ? V.pre_name : V.sel_name);
            vl_message(VL_DONE, real == M_PUTBACK ? "Pre-restore backup is back" : "Restored", t);
            return;
        }
    }
    if (mgr_vmu_write_begin() != 0) {
        vl_message(VL_ERROR, "Cannot restore", "The Dreamcast is going back to the DC Toolbox menu. Nothing was written to the VMU.");
        return;
    }
    snprintf(t, sizeof t, "Writing VMU %s ...", sl);
    vl_busy(t, "Do not remove the VMU.", 0);
    st = vmuplat_commit_progress(V.target, src, base, &blocks, &ncrc, &err, vmu_cb, NULL, 1);
    mgr_vmu_write_end();
    vmu_event(V.target);
    if (st == 200) {
        snprintf(t, sizeof t, "Reading VMU %s back ...", sl);
        vl_busy(t, NULL, 0);
        r = vmuplat_read(V.target, s_tmp, &c2, vmu_cb, NULL);
        if (r != 200) { vl_fail(real, "the VMU cannot be read back"); return; }
        if (memcmp(s_tmp, src, VMU_IMAGE_SIZE)) { vl_fail(real, "the VMU read back differs"); return; }
        V.blocks = blocks;
        if (real == M_PUTBACK) snprintf(t, sizeof t, "%s is back on VMU %s: %d blocks written, the VMU read back and equal.", V.pre_name, sl, blocks);
        else snprintf(t, sizeof t, "VMU %s holds %s: %d blocks written, the VMU read back and equal.  Pre-restore backup: %s.", sl, V.sel_name,
                      blocks, V.pre_name[0] ? V.pre_name : "none");
        V.note[0] = 0;
        vl_message(VL_DONE, real == M_PUTBACK ? "Pre-restore backup is back" : "Restored", t);
        mgr_log("vmu local: VMU %s <- %s, %d blocks", sl, real == M_PUTBACK ? V.pre_name : V.sel_name, blocks);
        return;
    }
    /* the guards of the commit (the VMU there, its version, its root block) come before its first block write */
    if ((st == 412 || st == 404 || st == 503) && mode == M_RESTORE) {
        snprintf(t, sizeof t, "VMU %s %s. Nothing was written to it.  Pre-restore backup: %s.", sl,
                 st == 404 ? "was removed" : st == 503 ? "could not be read" : "changed or was swapped since the check", V.pre_name);
        vl_message(VL_ERROR, "Not restored", t);
        return;
    }
    vl_fail(real, st == 404 ? "the VMU was removed" : err ? err : "write / verify failed");
}

/* ------------------------------------------------------------------ open / close */

static void guards_reset(void)
{
    memset(V.g, 0, sizeof V.g);
    V.prev = VL_PAD_BITS;                       /* everything counts as held until it is seen released */
    V.need_release = 1;
}

int mgr_vmul_open(void)
{
    int code, inflight;
    char why[112];
    lock_st();
    if (s_active) { unlock_st(); return VL_OPEN_ALREADY; }
    if (g_mgr.leaving || g_mgr.net_down) {
        unlock_st();
        mgr_ui_note("VMU backup refused: the Manager is leaving");
        return VL_OPEN_LEAVING;
    }
    s_active = 1;                               /* first: no new SD / VMU request starts from here on */
    inflight = s_inflight;
    unlock_st();
    code = mgr_vmul_decide(mgr_approval_pending(), mgr_busy_job(NULL, 0) || mgr_guard_busy_folder_set() || mgr_vmu_writes_running() > 0,
                           inflight, 0);
    if (code != VL_OPEN_OK) {
        lock_st();
        s_active = 0;
        unlock_st();
        mgr_ui_note("%s", code == VL_OPEN_PROMPT ? "VMU backup refused: answer the question first"
                          : code == VL_OPEN_JOB  ? "VMU backup refused: a PC job is running"
                                                 : "VMU backup refused: the PC is busy, try again");
        return code;
    }
    memset(&V, 0, sizeof V);
    guards_reset();
    V.last_ka = V.last_poll = mgr_ms();
    mgr_log("vmu local: open");
    if (!g_hb_on) mgr_vmu_poll();               /* no worker (no network): look for the VMUs here */
    vl_busy("Opening the SD card ...", NULL, 0);
    lock_sd();
    if (vl_arm(why, sizeof why) != 0) {
        unlock_sd();
        vl_message(VL_UNAVAIL, "VMU backup is not available here", why);
        return VL_OPEN_OK;
    }
    vl_vmus();                                  /* the cursor starts on the first item */
    vl_scan(1);
    unlock_sd();
    vl_list(0);
    return VL_OPEN_OK;
}

static void vl_close(void)
{
    int held = 0;
    lock_sd();
    /* a PC's paused upload (its ~NGTMP.$$$ elsewhere) is not dropped: the session stays armed for the PC to finish and
       end it (R276 addendum) */
    if (V.wrote && mgr_session_state() == SES_ARMED && mgr_sd_upload_held()) held = 1;
    else if (V.wrote && mgr_session_state() == SES_ARMED) mgr_session_end(NULL);  /* RESET then (the red notice) */
    else if (!V.wrote && V.armed_here) {
        if (mgr_session_state() == SES_ARMED) mgr_session_end(NULL);
        if (V.from_idle) mgr_session_restore_idle();    /* nothing written: as the PC left it */
    }
    unlock_sd();
    mgr_log("vmu local: closed (%s)", V.wrote ? "the card was written" : "nothing written");
    V.state = VL_OFF;
    lock_st();
    s_active = 0;
    s_closed_redraw = 1;
    unlock_st();
    mgr_ui_note("%s", held ? "VMU backup closed: the PC's upload goes on, then RESET"
                      : V.wrote ? "VMU backup closed: the SD card was written" : "VMU backup closed");
}

/* ------------------------------------------------------------------ the pad */

static void move(int d)
{
    int n = V.state == VL_TARGET ? V.ntgt : nitems();
    int *c = V.state == VL_TARGET ? &V.tcur : &V.cursor;
    if (!n) return;
    *c += d;
    if (*c < 0) *c = d < -1 ? 0 : n - 1;
    else if (*c >= n) *c = d > 1 ? n - 1 : 0;
}

static void press_a(void)
{
    switch (V.state) {
    case VL_LIST:
        if (V.cursor < V.nvmu) do_backup(V.vmu[V.cursor]);
        else if (V.cursor - V.nvmu < V.nbk) choose_backup(V.cursor - V.nvmu);
        break;
    case VL_TARGET:
        if (V.ntgt) choose_target();
        else choose_backup(V.sel);              /* "plug one in and press A": the slots again */
        break;
    case VL_DONE: case VL_ERROR: case VL_SAME:
        vl_list(V.dirty);
        break;
    default:
        break;
    }
}

static void press_b(void)
{
    switch (V.state) {
    case VL_LIST: case VL_UNAVAIL: vl_close(); break;
    case VL_CONFIRM: case VL_UNREAD: vl_state(VL_TARGET); break;
    case VL_FAIL: {
        char sl[3];
        slot_name(V.target, sl);
        snprintf(V.note, sizeof V.note, "VMU %s may be inconsistent: restore it again", sl);
        vl_list(V.dirty);
        break;
    }
    case VL_TARGET: case VL_DONE: case VL_ERROR: case VL_SAME: vl_list(V.dirty); break;
    default: break;
    }
}

static void hold_fired(uint32_t btn)
{
    switch (V.state) {
    case VL_UNREAD: if (btn == MGR_BTN_A) { V.mode = M_RESTORE; vl_state(VL_CONFIRM); } break;
    case VL_CONFIRM: if (btn == MGR_BTN_A) do_write(V.mode); break;
    case VL_FAIL:
        if (btn == MGR_BTN_A) do_write(M_RETRY);
        else if (btn == MGR_BTN_X && V.pre_done) { V.mode = M_PUTBACK; do_write(M_PUTBACK); }
        break;
    default: break;
    }
}

void mgr_vmul_pad(uint32_t pad, uint32_t buttons, uint32_t now)
{
    static const uint32_t bits[9] = { MGR_BTN_A, MGR_BTN_B, MGR_BTN_START, MGR_BTN_X, MGR_BTN_Y, MGR_BTN_UP, MGR_BTN_DOWN, MGR_BTN_LEFT, MGR_BTN_RIGHT };
    uint32_t lev = 0, press;
    int st = V.state;
    if (!mgr_vmul_active() || st == VL_OFF || st == VL_BUSY) return;
    for (int i = 0; i < 9; i++)
        if (ng_btnguard_update(&V.g[i], pad, (buttons & bits[i]) != 0, now)) lev |= bits[i];
    press = lev & ~V.prev;
    V.prev = lev;
    /* holds (A, and X on the failure screen): the button alone, and only after it was seen released on this screen */
    if (st == VL_CONFIRM || st == VL_UNREAD || st == VL_FAIL) {
        uint32_t hb = lev == MGR_BTN_A ? MGR_BTN_A : lev == MGR_BTN_X && st == VL_FAIL ? MGR_BTN_X : 0;
        if (V.need_release) {
            if (!(lev & (MGR_BTN_A | MGR_BTN_X))) V.need_release = 0;
        } else if (hb) {
            if (!V.holding || V.hold_btn != hb) { V.holding = 1; V.hold_since = now; V.hold_btn = hb; V.fired = 0; }
            V.hold_ms = now - V.hold_since;
            if (!V.fired && V.hold_ms >= MGR_VMUL_HOLD_MS) {
                V.fired = 1;
                hold_fired(hb);
                return;
            }
        } else {
            V.hold_since = V.hold_ms = 0;
            V.holding = 0;
            V.fired = 0;
        }
        if (V.hold_btn == 0) V.hold_btn = MGR_BTN_A;
    }
    /* auto-repeat (as netgd-menu's list, nm_input.c): UP or DOWN alone, pressed on a list and still held, moves again
       after MGR_VMUL_REPEAT_DELAY_MS and then every MGR_VMUL_REPEAT_PERIOD_MS.  Only the press that started on the list
       counts: a button held into it from another screen does not run */
    {
        uint32_t dir = lev;
        int list = st == VL_LIST || st == VL_TARGET;
        if (!list || (dir != MGR_BTN_UP && dir != MGR_BTN_DOWN)) {
            V.rep_btn = 0;
        } else if (press & dir) {
            V.rep_btn = dir;
            V.rep_next = now + MGR_VMUL_REPEAT_DELAY_MS;
        } else if (V.rep_btn == dir && (int32_t)(now - V.rep_next) >= 0) {
            V.rep_next = now + MGR_VMUL_REPEAT_PERIOD_MS;
            press |= dir;
        }
    }
    if (press & MGR_BTN_B) press_b();
    else if (press & MGR_BTN_A) press_a();
    else if (press & MGR_BTN_UP) move(-1);
    else if (press & MGR_BTN_DOWN) move(1);
    else if (press & MGR_BTN_LEFT) move(-MGR_VMUL_LIST_ROWS);
    else if (press & MGR_BTN_RIGHT) move(MGR_VMUL_LIST_ROWS);
    if (V.state != VL_OFF) vl_publish();
}

/* ------------------------------------------------------------------ drawing, the API, the loop without a network */

int mgr_vmul_draw(void)
{
    char r[ROWS][MGR_UI_COLS + 1], l[64];
    lock_st();
    if (!s_active) { unlock_st(); return 0; }
    memcpy(r, s_rows, sizeof r);
    unlock_st();
    mgr_plat_prompt("");
    mgr_plat_banner(0, NULL, NULL, NULL, 0);
    for (int i = 0; i < ROWS; i++) mgr_plat_draw(i, r[i]);
    if (g_hb_on) {
        mgr_ui_hb_line(l, sizeof l);
        mgr_plat_draw(MGR_HB_ROW, l);
        mgr_plat_draw(16, "");
        mgr_vmu_status_line(l, sizeof l);
        mgr_plat_draw(MGR_VMU_ROW, l);
    } else {
        for (int i = ROWS; i < 18; i++) mgr_plat_draw(i, "");
    }
    return 1;
}

int mgr_vmul_http_begin(const mgr_req_t *rq, mgr_resp_t *rs)
{
    int busy;
    if (rq->nseg < 2 || strcmp(rq->seg[0], "api") ||
        (strcmp(rq->seg[1], "sd") && strcmp(rq->seg[1], "vmu") && strcmp(rq->seg[1], "session")))
        return 0;
    lock_st();
    busy = s_active;
    if (!busy) s_inflight++;
    unlock_st();
    if (busy) {
        jw_str(rs_err(rs, 409, "busy", "the VMU backup screen is open on the Dreamcast (B closes it)"), "job", "vmu_local");
        return -1;
    }
    return 1;
}

void mgr_vmul_http_end(int counted)
{
    if (counted <= 0) return;
    lock_st();
    s_inflight--;
    unlock_st();
}

int mgr_vmul_idle_tick(void)
{
    uint32_t t = mgr_ms();
    int redraw;
    lock_st();
    redraw = s_closed_redraw;
    s_closed_redraw = 0;
    unlock_st();
    if (!mgr_vmul_active()) return redraw;
    if (t - V.last_ka >= g_mgr.keepalive_ms) {
        V.last_ka = t;
        mgr_session_keepalive();
    }
    if (t - V.last_poll >= 500u) {
        V.last_poll = t;
        mgr_vmu_poll();
    }
    if (t - V.last_frame >= 250u) {
        V.last_frame = t;
        return 1;
    }
    return 0;
}

void mgr_vmul_info(mgr_vmul_info_t *o)
{
    memset(o, 0, sizeof *o);
    o->state = V.state;
    o->cursor = V.state == VL_TARGET ? V.tcur : V.cursor;
    o->items = V.state == VL_TARGET ? V.ntgt : nitems();
    o->backups = V.nbk;
    o->files_total = V.total;
    o->wrote = V.wrote;
    o->armed_here = V.armed_here;
    o->pre_done = V.pre_done;
    o->blocks = V.blocks;
    o->changed = V.changed;
    o->next_seq = V.next_seq;
    snprintf(o->last_file, sizeof o->last_file, "%s", V.last_file);
    snprintf(o->pre_file, sizeof o->pre_file, "%s", V.pre_name);
    snprintf(o->error, sizeof o->error, "%s", V.err);
}

void mgr_vmul_item(int i, char *out, size_t n) { list_item(i, out, n); }
