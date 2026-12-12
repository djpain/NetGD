#include <string.h>
#include "nm_pvr.h"

#define OUT NM_PVR_OUT

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

static int pow2(uint32_t v) { return v && !(v & (v - 1)); }

static uint32_t compact(uint32_t v)         /* the even bits of v, packed */
{
    v &= 0x55555555u;
    v = (v | (v >> 1)) & 0x33333333u;
    v = (v | (v >> 2)) & 0x0F0F0F0Fu;
    v = (v | (v >> 4)) & 0x00FF00FFu;
    v = (v | (v >> 8)) & 0x0000FFFFu;
    return v;
}

void nm_pvr_untwiddle(uint32_t i, uint32_t *x, uint32_t *y)
{
    *y = compact(i);
    *x = compact(i >> 1);
}

static uint16_t rgb565(uint32_t r, uint32_t g, uint32_t b)
{
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

/* a texel -> 8-bit r, g, b with its alpha blended onto the panel colour */
static void texel_rgb(int fmt, uint32_t v, uint32_t *r, uint32_t *g, uint32_t *b)
{
    uint32_t a, R, G, B;
    if (fmt == NM_PVR_RGB565) {
        R = (v >> 11) & 31; G = (v >> 5) & 63; B = v & 31;
        *r = R << 3 | R >> 2; *g = G << 2 | G >> 4; *b = B << 3 | B >> 2;
        return;
    }
    if (fmt == NM_PVR_ARGB1555) {
        if (!(v & 0x8000)) { *r = NM_PVR_BG_R; *g = NM_PVR_BG_G; *b = NM_PVR_BG_B; return; }
        R = (v >> 10) & 31; G = (v >> 5) & 31; B = v & 31;
        *r = R << 3 | R >> 2; *g = G << 3 | G >> 2; *b = B << 3 | B >> 2;
        return;
    }
    a = ((v >> 12) & 15) * 17;
    R = ((v >> 8) & 15) * 17; G = ((v >> 4) & 15) * 17; B = (v & 15) * 17;
    *r = (R * a + NM_PVR_BG_R * (255 - a) + 127) / 255;
    *g = (G * a + NM_PVR_BG_G * (255 - a) + 127) / 255;
    *b = (B * a + NM_PVR_BG_B * (255 - a) + 127) / 255;
}

static void put(uint16_t *out, uint32_t x, uint32_t y, uint16_t c)
{
    if (x < OUT && y < OUT) out[y * OUT + x] = c;
}

static void fill(uint16_t *out, uint32_t x, uint32_t y, uint32_t f, uint16_t c)
{
    for (uint32_t j = 0; j < f; j++)
        for (uint32_t i = 0; i < f; i++) put(out, x + i, y + j, c);
}

/* bytes before the level of `s` in a 16-bit twiddled mipmapped texture (the 1 x 1 level sits at 6), and in a VQ one's
   index data (after the codebook) */
static uint32_t mip16_off(uint32_t s)
{
    uint32_t o = 6;
    for (uint32_t k = 1; k < s; k <<= 1) o += k * k * 2;
    return o;
}

static uint32_t mipvq_off(uint32_t s)
{
    uint32_t o = 1;
    if (s <= 1) return 0;
    for (uint32_t k = 2; k < s; k <<= 1) o += (k / 2) * (k / 2);
    return o;
}

int nm_pvr_head(nm_pvr_t *d, const uint8_t *b, uint32_t n, uint32_t fsize, uint16_t *out)
{
    uint32_t p = 0, base, w, h, lv;
    memset(d, 0, sizeof *d);
    if (n > fsize) n = fsize;
    if (n >= 8 && !memcmp(b, "GBIX", 4)) {
        uint32_t gl = le32(b + 4);
        if (gl > NM_PVR_GBIX_MAX) return -1;
        p = 8 + gl;
    }
    if (n < 16 || p > n - 16 || memcmp(b + p, "PVRT", 4)) return -1;
    d->pixfmt = b[p + 8];
    d->datfmt = b[p + 9];
    w = le16(b + p + 12);
    h = le16(b + p + 14);
    base = p + 16;
    if (d->pixfmt != NM_PVR_ARGB1555 && d->pixfmt != NM_PVR_RGB565 && d->pixfmt != NM_PVR_ARGB4444) return -1;
    if (!w || !h || w > 1024 || h > 1024) return -1;
    d->w = w; d->h = h;
    switch (d->datfmt) {
    case NM_PVR_TWID:
        if (w != h || !pow2(w) || w > 512) return -1;
        d->lv = w; d->data_off = base; d->data_len = w * w * 2;
        break;
    case NM_PVR_TWID_MIP:
        if (w != h || !pow2(w)) return -1;
        lv = w < OUT ? w : OUT;
        d->lv = lv; d->data_off = base + mip16_off(lv); d->data_len = lv * lv * 2;
        break;
    case NM_PVR_VQ:
        if (w != h || !pow2(w) || w < 2 || w > 512) return -1;
        d->vq = 1; d->lv = w; d->cb_off = base; d->data_off = base + 2048; d->data_len = (w / 2) * (w / 2);
        break;
    case NM_PVR_VQ_MIP:
        if (w != h || !pow2(w) || w < 2) return -1;
        lv = w < OUT ? w : OUT;
        d->vq = 1; d->lv = lv; d->cb_off = base; d->data_off = base + 2048 + mipvq_off(lv); d->data_len = (lv / 2) * (lv / 2);
        break;
    case NM_PVR_RECT: case NM_PVR_STRIDE:
        d->rect = 1; d->data_off = base; d->data_len = w * h * 2;
        if (w >= h) { d->dw = OUT; d->dh = h * OUT / w; } else { d->dh = OUT; d->dw = w * OUT / h; }
        if (!d->dw) d->dw = 1;
        if (!d->dh) d->dh = 1;
        d->dx = (OUT - d->dw) / 2; d->dy = (OUT - d->dh) / 2;
        break;
    default:
        return -1;
    }
    d->lo = d->vq ? d->cb_off : d->data_off;
    d->hi = d->data_off + d->data_len;
    if (d->hi > fsize || d->hi - d->lo > NM_PVR_MAXREAD) return -1;
    d->next = d->lo;
    {
        uint16_t bg = rgb565(NM_PVR_BG_R, NM_PVR_BG_G, NM_PVR_BG_B);
        for (uint32_t i = 0; i < OUT * OUT; i++) out[i] = bg;
    }
    return 0;
}

/* rectangle: the texel row / column a picture row / column samples (its centre) */
static uint32_t samp(uint32_t o, uint32_t src, uint32_t dst) { return (2 * o + 1) * src / (2 * dst); }

static void texel(nm_pvr_t *d, uint32_t v, uint16_t *out)
{
    uint32_t r, g, b, x, y;
    texel_rgb(d->pixfmt, v, &r, &g, &b);
    if (d->rect) {
        uint32_t oy, ox;
        if (d->rx == 0)                                         /* a new row: the first picture row at or after it */
            while (d->oy0 < d->dh && samp(d->oy0, d->h, d->dh) < d->ry) d->oy0++;
        if (d->oy0 < d->dh && samp(d->oy0, d->h, d->dh) == d->ry) {
            ox = d->rx * d->dw / d->w;                          /* <= the first column sampling this texel */
            while (ox > 0 && samp(ox - 1, d->w, d->dw) >= d->rx) ox--;
            for (; ox < d->dw && samp(ox, d->w, d->dw) <= d->rx; ox++) {
                if (samp(ox, d->w, d->dw) != d->rx) continue;
                for (oy = d->oy0; oy < d->dh && samp(oy, d->h, d->dh) == d->ry; oy++)
                    put(out, d->dx + ox, d->dy + oy, rgb565(r, g, b));
            }
        }
        if (++d->rx == d->w) { d->rx = 0; d->ry++; }
        if (++d->n == d->w * d->h) d->done = 1;
        return;
    }
    if (d->lv >= OUT) {                                         /* a box of f x f texels, contiguous in twiddled order */
        uint32_t f = d->lv / OUT, grp = f * f;
        d->sr += r; d->sg += g; d->sb += b;
        if ((d->n + 1) % grp == 0) {
            nm_pvr_untwiddle(d->n / grp, &x, &y);
            put(out, x, y, rgb565(d->sr / grp, d->sg / grp, d->sb / grp));
            d->sr = d->sg = d->sb = 0;
        }
    } else {
        uint32_t f = OUT / d->lv;
        nm_pvr_untwiddle(d->n, &x, &y);
        fill(out, x * f, y * f, f, rgb565(r, g, b));
    }
    if (++d->n == d->lv * d->lv) d->done = 1;
}

static void vq_index(nm_pvr_t *d, uint32_t e, uint16_t *out)
{
    const uint8_t *c = d->cb + e * 8;                           /* e < 256: inside the 2048-byte codebook */
    uint32_t r[4], g[4], b[4], x, y, blocks = d->lv / 2;
    for (int k = 0; k < 4; k++) texel_rgb(d->pixfmt, le16(c + 2 * k), &r[k], &g[k], &b[k]);
    if (blocks >= OUT) {                                        /* f x f blocks (4 texels each) per pixel */
        uint32_t f = blocks / OUT, grp = f * f;
        for (int k = 0; k < 4; k++) { d->sr += r[k]; d->sg += g[k]; d->sb += b[k]; }
        if ((d->n + 1) % grp == 0) {
            nm_pvr_untwiddle(d->n / grp, &x, &y);
            put(out, x, y, rgb565(d->sr / (4 * grp), d->sg / (4 * grp), d->sb / (4 * grp)));
            d->sr = d->sg = d->sb = 0;
        }
    } else {                                                    /* the 2 x 2 texels, each f x f pixels */
        uint32_t f = OUT / d->lv;
        nm_pvr_untwiddle(d->n, &x, &y);
        for (int k = 0; k < 4; k++)                             /* in the block: bit 0 = y, bit 1 = x */
            fill(out, (2 * x + (uint32_t)(k >> 1)) * f, (2 * y + (uint32_t)(k & 1)) * f, f, rgb565(r[k], g[k], b[k]));
    }
    if (++d->n == blocks * blocks) d->done = 1;
}

int nm_pvr_feed(nm_pvr_t *d, uint32_t off, const uint8_t *b, uint32_t n, uint16_t *out)
{
    uint32_t i = 0;
    if (d->done) return 1;
    if (off > d->next) return -1;
    if ((uint64_t)off + n <= d->next) return 0;                 /* nothing new */
    i = d->next - off;
    for (; i < n && !d->done; i++) {
        uint32_t p = off + i;
        if (p >= d->hi) break;
        if (d->vq && p >= d->cb_off && p < d->cb_off + 2048) d->cb[p - d->cb_off] = b[i];
        else if (p >= d->data_off) {
            uint32_t k = p - d->data_off;
            if (d->vq) vq_index(d, b[i], out);
            else if (k & 1) texel(d, (uint32_t)d->part | (uint32_t)b[i] << 8, out);
            else d->part = b[i];
        }
        d->next = p + 1;
    }
    if (d->next >= d->hi) d->done = 1;                          /* every byte asked for came */
    return d->done;
}
