/* The menu's settings on the SD card: nm_store.h.  LOG R277.  Nothing here has run on a Dreamcast. */
#include <stdio.h>
#include <string.h>
#include "nm_store.h"
#include "ngfs.h"
#include "ngdev.h"
#include "fwctl.h"
#include "crc32.h"
#include "ff.h"

/* ------------------------------------------------------------------ the format */

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }
static uint32_t get16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t get32(const uint8_t *p) { return get16(p) | get16(p + 2) << 16; }

void nm_settings_defaults(nm_settings_t *s)
{
    memset(s, 0, sizeof *s);
    s->sort = NM_SORT_NUMBER;
    s->lang = 0;
}

static int put_str(uint8_t *pay, uint32_t *n, uint32_t max, const char *str)
{
    size_t l = strlen(str);
    if (l > NM_FOLDER_MAX || *n + l + 1 > max) return -1;
    memcpy(pay + *n, str, l + 1);
    *n += (uint32_t)l + 1;
    return 0;
}

/* the payload of `s` into pay (at most max bytes): its length, or -1 */
static int payload(const nm_settings_t *s, uint8_t *pay, uint32_t max)
{
    uint32_t n = 4;
    if (s->nfav < 0 || s->nfav > NM_SET_FAV_MAX || max < 4) return -1;
    pay[0] = s->sort;
    pay[1] = s->lang;
    put16(pay + 2, (uint32_t)s->nfav);
    if (put_str(pay, &n, max, s->last_folder) || put_str(pay, &n, max, s->last_disc)) return -1;
    for (int i = 0; i < s->nfav; i++)
        if (put_str(pay, &n, max, s->fav[i])) return -1;
    if (n + s->extra_len > max) return -1;
    memcpy(pay + n, s->extra, s->extra_len);
    return (int)(n + s->extra_len);
}

static uint32_t slot_crc(const uint8_t *slot, uint32_t len)
{
    return ng_crc32(ng_crc32(0, slot, 16), slot + NM_SET_HDR, len);
}

int nm_settings_encode(const nm_settings_t *s, uint32_t seq, uint8_t slot[NM_SET_SLOT])
{
    int len;
    memset(slot, 0, NM_SET_SLOT);
    len = payload(s, slot + NM_SET_HDR, NM_SET_SLOT - NM_SET_HDR);
    if (len < 0) return -1;
    memcpy(slot, "NGMS", 4);
    put16(slot + 4, NM_SET_VERSION);
    put16(slot + 6, NM_SET_HDR);
    put32(slot + 8, seq);
    put32(slot + 12, (uint32_t)len);
    put32(slot + 16, slot_crc(slot, (uint32_t)len));
    return 0;
}

/* one NUL-terminated folder name at *at (below end): copied, *at moved past it; -1 bad (too long, no NUL, '/', '\', control) */
static int get_str(const uint8_t *p, uint32_t *at, uint32_t end, char *out)
{
    uint32_t i = *at;
    for (; i < end && p[i]; i++)
        if (p[i] < 0x20 || p[i] == '/' || p[i] == '\\' || i - *at >= NM_FOLDER_MAX) return -1;
    if (i >= end) return -1;
    memcpy(out, p + *at, i - *at);
    out[i - *at] = 0;
    *at = i + 1;
    return 0;
}

int nm_settings_decode(const uint8_t slot[NM_SET_SLOT], nm_settings_t *s, uint32_t *seq)
{
    uint32_t ver, hdr, len, at = 4, end;
    const uint8_t *pay = slot + NM_SET_HDR;
    static nm_settings_t t;                     /* filled before *s is touched: a bad slot leaves *s alone */
    if (memcmp(slot, "NGMS", 4)) return NM_SLOT_BAD;
    ver = get16(slot + 4);
    hdr = get16(slot + 6);
    len = get32(slot + 12);
    if (ver == 0) return NM_SLOT_BAD;
    /* review of R278/R279: "NGMS" with a version or a header size this menu does not know is a later format (its CRC may
       cover a layout we cannot tell): never written over */
    if (ver != NM_SET_VERSION || hdr != NM_SET_HDR) { *seq = get32(slot + 8); return NM_SLOT_NEWER; }
    if (len > NM_SET_SLOT - NM_SET_HDR || get32(slot + 16) != slot_crc(slot, len)) return NM_SLOT_BAD;
    end = len;
    if (len < 4) return NM_SLOT_BAD;
    nm_settings_defaults(&t);
    t.sort = pay[0];
    t.lang = pay[1] <= 2 ? pay[1] : 0;
    t.nfav = (int)get16(pay + 2);
    if (t.nfav > NM_SET_FAV_MAX) return NM_SLOT_BAD;
    if (get_str(pay, &at, end, t.last_folder) || get_str(pay, &at, end, t.last_disc)) return NM_SLOT_BAD;
    for (int i = 0; i < t.nfav; i++)
        if (get_str(pay, &at, end, t.fav[i])) return NM_SLOT_BAD;
    t.extra_len = (uint16_t)(end - at);
    memcpy(t.extra, pay + at, t.extra_len);
    for (uint32_t i = NM_SET_HDR + len; i < NM_SET_SLOT; i++)         /* the rest is zero: a torn tail is not a slot */
        if (slot[i]) return NM_SLOT_BAD;
    *s = t;
    *seq = get32(slot + 8);
    return NM_SLOT_OK;
}

int nm_settings_fits(const nm_settings_t *s)
{
    static uint8_t slot[NM_SET_SLOT];
    return nm_settings_encode(s, 0, slot) == 0;
}

int nm_settings_pick(const uint8_t file[NM_SET_SIZE], nm_settings_t *s, uint32_t *seq, int *newer)
{
    static nm_settings_t a[2];
    uint32_t q[2] = { 0, 0 };
    int r[2], best = -1;
    *newer = 0;
    for (int i = 0; i < 2; i++) r[i] = nm_settings_decode(file + i * NM_SET_SLOT, &a[i], &q[i]);
    /* a slot of a later format anywhere: this menu reads what it can (its own slot) but never writes the file */
    for (int i = 0; i < 2; i++) {
        if (r[i] == NM_SLOT_NEWER) { *newer = 1; *seq = q[i]; continue; }
        if (r[i] != NM_SLOT_OK) continue;
        if (best < 0 || (int32_t)(q[i] - q[best]) > 0) best = i;
    }
    if (best < 0) { nm_settings_defaults(s); return -1; }
    *s = a[best];
    *seq = q[best];
    return best;
}

/* ------------------------------------------------------------------ the store */

static uint8_t g_file[NM_SET_SIZE] __attribute__((aligned(32)));
static uint8_t g_back[NM_SET_SIZE] __attribute__((aligned(32)));

void nm_store_init(nm_store_t *st)
{
    memset(st, 0, sizeof *st);
    nm_settings_defaults(&st->cur);
    st->mode = NM_STORE_NONE;
    st->slot = -1;
}

static void fail(nm_store_t *st, const char *why)
{
    snprintf(st->why, sizeof st->why, "%s", why);
    st->mode = NM_STORE_FAILED;
    st->fails++;
}

static void remember_saved(nm_store_t *st, const uint8_t *slot)
{
    st->saved_len = get32(slot + 12);
    memcpy(st->saved, slot + NM_SET_HDR, st->saved_len);
    st->have_saved = 1;
}

/* a MENU.DAT this menu must not write: kept as it is (RAM only) */
static void bad(nm_store_t *st, int can_write, const char *why)
{
    snprintf(st->why, sizeof st->why, "%s", why);
    st->mode = can_write ? NM_STORE_BAD : NM_STORE_RAM;
}

/* our file (a slot starts "NGMS") or a file of zeros: anything else is not overwritten */
static int ours_or_zero(const uint8_t *f)
{
    if (!memcmp(f, "NGMS", 4) || !memcmp(f + NM_SET_SLOT, "NGMS", 4)) return 1;
    for (uint32_t i = 0; i < NM_SET_SIZE; i++)
        if (f[i]) return 0;
    return 1;
}

/* the firmware's SD session is still armed (KOS g1ata has no time limits: never touch device 1 after it ended).
   *io_err: INFO's count of the card errors of the session (b4 fails a write the card refused; KOS g1ata's PIO write did
   not look at ERR), compared again after the save */
static int still_armed(uint32_t *io_err)
{
    ng_sdwinfo_t in;
    if (fw_sdw_info(&in) != 0 || !(in.flags & FW_SDW_INFO_ARMED)) return 0;
    *io_err = in.io_err;
    return 1;
}

/* after the save's writes: armed still and no new card error (the directory change of the first save is not covered
   by the read-back, which may come from the cache) */
static const char *card_error(uint32_t io_err0)
{
    ng_sdwinfo_t in;
    if (fw_sdw_info(&in) != 0 || !(in.flags & FW_SDW_INFO_ARMED)) return "session lost after the write";
    return in.io_err != io_err0 ? "card write error" : NULL;
}

void nm_store_load(nm_store_t *st, int can_write, int keep_cur)
{
    FIL fp;
    FRESULT r;
    UINT got = 0;
    uint32_t lba = 0, size = 0;
    int newer = 0, ext, pick;
    nm_settings_t s;
    FILINFO fi;
    if (st->mode == NM_STORE_FAILED && keep_cur) return;            /* nothing more this start */
    st->slot = -1;
    st->have_saved = 0;
    r = f_open(&fp, NM_SET_PATH, FA_READ);
    if (r == FR_NO_FILE || r == FR_NO_PATH) {
        st->mode = can_write ? NM_STORE_NEW : NM_STORE_RAM;
        return;
    }
    if (r != FR_OK) { fail(st, "open failed"); return; }
    size = (uint32_t)f_size(&fp);
    if (size == NM_SET_SIZE) r = f_read(&fp, g_file, NM_SET_SIZE, &got);
    f_close(&fp);
    if (size != NM_SET_SIZE) { bad(st, can_write, "wrong size"); return; }
    if (r != FR_OK || got != NM_SET_SIZE) { fail(st, "read failed"); return; }
    if (!ours_or_zero(g_file)) { bad(st, can_write, "not a settings file"); return; }
    pick = nm_settings_pick(g_file, &s, &st->seq, &newer);
    if (!keep_cur) st->cur = s;
    if (pick >= 0) { st->slot = pick; remember_saved(st, g_file + pick * NM_SET_SLOT); }
    else st->seq = newer ? st->seq : 0;
    if (!can_write) { st->mode = NM_STORE_RAM; return; }
    if (newer) { st->mode = NM_STORE_NEWER; return; }
    if (f_stat(NM_SET_PATH, &fi) != FR_OK) { fail(st, "stat failed"); return; }
    if (fi.fattrib & AM_RDO) { bad(st, can_write, "read-only"); return; }
    ext = ngfs_file_extent(NM_SET_PATH, &lba, &size);
    if (ext < 0) { fail(st, "extent read failed"); return; }
    if (ext != 0 || size != NM_SET_SIZE || !lba) { bad(st, can_write, "not one run"); return; }
    st->mode = NM_STORE_READY;
    st->lba = lba;
}

/* THE one place the menu lifts the block layer's read-only for a save: 8 sectors of the settings file, in place */
static int write_slot(uint32_t lba, const uint8_t *buf)
{
    int r;
    if (!ngblk_readonly) return -1;            /* only on the light mount */
    ngblk_readonly = 0;
    r = ngblk_write(lba, NM_SET_SLOT / 512, buf);
    if (r == 0 && ngdev_flush() != 0) r = -1;
    ngblk_readonly = 1;
    return r;
}

/* the sectors read back equal buf, and the firmware's own read of them (VERIFY) has buf's CRC-32 */
static int verify(nm_store_t *st, uint32_t lba, const uint8_t *buf, uint32_t n)
{
    uint32_t crc = 0;
    if (ngblk_read(lba, n / 512, g_back) != 0 || memcmp(g_back, buf, n)) return -1;
    st->verify_calls++;
    if (fw_sdw_verify(lba, n, 0, &crc) != 0 || crc != ng_crc32(0, buf, n)) return -1;
    return 0;
}

int nm_store_save(nm_store_t *st)
{
    uint8_t *slot = g_file;
    uint32_t seq = st->slot >= 0 ? st->seq + 1 : 1, io0 = 0;
    if (st->mode != NM_STORE_READY && st->mode != NM_STORE_NEW) return 1;
    if (nm_settings_encode(&st->cur, seq, slot) != 0) { fail(st, "settings too large"); return -1; }
    if (st->have_saved && st->saved_len == get32(slot + 12) && !memcmp(st->saved, slot + NM_SET_HDR, st->saved_len))
        return 0;                               /* the card has it already */
    if (!st->have_saved) {                      /* no value on the card: the defaults need no file (and no first creation) */
        static nm_settings_t d;
        static uint8_t ds[NM_SET_SLOT];
        nm_settings_defaults(&d);
        nm_settings_encode(&d, seq, ds);
        if (!memcmp(ds, slot, NM_SET_SLOT)) return 0;
    }
    if (!still_armed(&io0)) { snprintf(st->why, sizeof st->why, "session not armed"); return 1; }   /* this save only */
    if (st->mode == NM_STORE_READY) {
        int target = st->slot == 0 ? 1 : 0;     /* the older slot (or the invalid one) */
        uint32_t lba = st->lba + (uint32_t)target * (NM_SET_SLOT / 512), l2 = 0, sz = 0;
        /* the file is still where it was read (the PC may have changed the card in between: a transfer screen) */
        if (ngfs_file_extent(NM_SET_PATH, &l2, &sz) != 0 || l2 != st->lba || sz != NM_SET_SIZE) { fail(st, "file moved"); return -1; }
        st->writes += NM_SET_SLOT / 512;
        if (write_slot(lba, slot) != 0) { fail(st, "write failed"); return -1; }
        if (verify(st, lba, slot, NM_SET_SLOT) != 0) { fail(st, "read-back differs"); return -1; }
        st->slot = target;
    } else {
        /* the first save: slot 0 = this value, slot 1 = zero; made as MENU.TMP and renamed (ngfs_light_create) */
        uint32_t lba = 0;
        ng_err_t e;
        memset(g_file + NM_SET_SLOT, 0, NM_SET_SLOT);
        st->creates++;
        e = ngfs_light_create(NM_SET_TMP, NM_SET_PATH, g_file, NM_SET_SIZE, NM_SET_FIND_BUDGET, &lba);
        if (e != NG_OK) {
            char w[48];
            snprintf(w, sizeof w, "create failed (%s)", ng_err_name(e));
            fail(st, w);
            return -1;
        }
        if (verify(st, lba, g_file, NM_SET_SIZE) != 0) { fail(st, "read-back differs"); return -1; }
        {                                       /* MENU.DAT is that file now */
            uint32_t l2 = 0, sz = 0;
            if (ngfs_file_extent(NM_SET_PATH, &l2, &sz) != 0 || l2 != lba || sz != NM_SET_SIZE) { fail(st, "new file not found"); return -1; }
        }
        st->mode = NM_STORE_READY;
        st->lba = lba;
        st->slot = 0;
    }
    {
        const char *ce = card_error(io0);
        if (ce) { fail(st, ce); return -1; }
    }
    st->seq = seq;
    remember_saved(st, slot);
    st->saves++;
    return 0;
}

const char *nm_store_status(const nm_store_t *st)
{
    switch (st->mode) {
    case NM_STORE_READY: case NM_STORE_NEW: return "kept on the SD card";
    case NM_STORE_RAM: return "not kept (firmware cannot write SD)";
    case NM_STORE_NEWER: return "not kept (file of a newer menu)";
    case NM_STORE_BAD: return "not kept (MENU.DAT unusable)";
    case NM_STORE_FAILED: return st->saves || st->writes || st->creates ? "not kept (SD card write failed)" : "not kept (SD card read error)";
    default: return "not kept (no SD card)";
    }
}
