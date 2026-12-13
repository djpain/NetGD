/* netgd-ui: the renderer (ui.h).  Portable C11; no allocation, no globals written except the missing-glyph counter. */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "ui.h"
#include "ui_font.h"

static int g_missing;
static uint32_t g_missing_cp;

int ui_glyph_missing(void) { return g_missing; }
uint32_t ui_glyph_missing_last(void) { return g_missing_cp; }
void ui_glyph_missing_reset(void) { g_missing = 0; g_missing_cp = 0; }

/* ------------------------------------------------------------------ small helpers */

typedef struct { int x0, y0, x1, y1; } box_t;          /* half-open */

static box_t mkbox(int x, int y, int w, int h) { box_t b = { x, y, x + w, y + h }; return b; }

static box_t isect(box_t a, box_t b)
{
    box_t r = { a.x0 > b.x0 ? a.x0 : b.x0, a.y0 > b.y0 ? a.y0 : b.y0, a.x1 < b.x1 ? a.x1 : b.x1, a.y1 < b.y1 ? a.y1 : b.y1 };
    return r;
}

static int empty(box_t b) { return b.x0 >= b.x1 || b.y0 >= b.y1; }

/* a over d, a = 0..32 (the 565 "interleave" blend: green in the high half, red and blue in the low one) */
static inline uint16_t blend(uint16_t d, uint16_t s, unsigned a)
{
    uint32_t D = (d | (uint32_t)d << 16) & 0x07E0F81Fu, S = (s | (uint32_t)s << 16) & 0x07E0F81Fu;
    uint32_t R = (D + (((S - D) * a) >> 5)) & 0x07E0F81Fu;
    return (uint16_t)(R | R >> 16);
}

static const uint8_t a4to32[16] = { 0, 2, 4, 6, 9, 11, 13, 15, 17, 19, 21, 23, 26, 28, 30, 32 };

/* 4 x 4 ordered dither, 0..15 */
static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

/* a colour given as 8.8 fixed components, quantised to 565 with dither level d (0..15) */
static inline uint16_t dith(int r88, int g88, int b88, int d)
{
    int t = d * 16 + 8;
    int r = (r88 * 31 / 255 + t) >> 8, g = (g88 * 63 / 255 + t) >> 8, b = (b88 * 31 / 255 + t) >> 8;
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    if (r < 0) r = 0;
    if (g < 0) g = 0;
    if (b < 0) b = 0;
    return (uint16_t)(r << 11 | g << 5 | b);
}

static void unpack(uint16_t c, int *r, int *g, int *b)
{
    *r = ((c >> 11) & 31) * 255 / 31;
    *g = ((c >> 5) & 63) * 255 / 63;
    *b = (c & 31) * 255 / 31;
}

/* ------------------------------------------------------------------ the background */

static const uint8_t bg_top[2][3] = { { 20, 26, 44 }, { 116, 18, 26 } };
static const uint8_t bg_bot[2][3] = { { 8, 10, 18 }, { 44, 6, 10 } };

static void fill_bg(uint16_t *fb, int bg, box_t b)
{
    if (bg < 0 || bg > 1) bg = 0;
    for (int y = b.y0; y < b.y1; y++) {
        uint16_t ph[4], *row = fb + y * UI_W;
        int c[3];
        for (int k = 0; k < 3; k++) c[k] = (bg_top[bg][k] * 256 * (UI_H - 1 - y) + bg_bot[bg][k] * 256 * y) / (UI_H - 1);
        for (int k = 0; k < 4; k++) ph[k] = dith(c[0], c[1], c[2], bayer[y & 3][k]);
        for (int x = b.x0; x < b.x1; x++) row[x] = ph[x & 3];
    }
}

/* ------------------------------------------------------------------ rounded corners */

/* coverage (0..32) of the pixel (px, py) of a w x h box with radius r, or -1 when it is fully inside */
static int corner_cov(int px, int py, int w, int h, int r)
{
    float dx, dy, d, a;
    if (r <= 0) return -1;
    if (px >= r && px < w - r) return -1;
    if (py >= r && py < h - r) return -1;
    dx = px < r ? (float)r - 0.5f - (float)px : (float)px + 0.5f - (float)(w - r);
    dy = py < r ? (float)r - 0.5f - (float)py : (float)py + 0.5f - (float)(h - r);
    if (dx <= 0 || dy <= 0) return -1;
    d = sqrtf(dx * dx + dy * dy);
    a = (float)r - d + 0.5f;
    if (a >= 1.0f) return -1;
    if (a <= 0.0f) return 0;
    return (int)(a * 32.0f + 0.5f);
}

/* ------------------------------------------------------------------ fonts */

uint32_t ui_utf8_next(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = p[0];
    int n = 0;
    if (c < 0x80) { *s += 1; return c; }
    if ((c & 0xE0) == 0xC0) { c &= 0x1F; n = 1; }
    else if ((c & 0xF0) == 0xE0) { c &= 0x0F; n = 2; }
    else if ((c & 0xF8) == 0xF0) { c &= 0x07; n = 3; }
    else { *s += 1; return 0xFFFD; }
    for (int i = 1; i <= n; i++) {
        if ((p[i] & 0xC0) != 0x80) { *s += 1; return 0xFFFD; }
        c = c << 6 | (p[i] & 0x3F);
    }
    *s += 1 + n;
    return c;
}

static const ui_glyph_t *find_in(const ui_font_t *f, uint32_t cp)
{
    int lo = 0, hi = (int)f->n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (f->g[mid].cp == cp) return &f->g[mid];
        if (f->g[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
    return NULL;
}

/* the glyph of cp in font fi; a font without it borrows it from the 18 px bold / 15 px fonts (always there for every
   scanned string), then '?' (counted: the tests want none) */
static const ui_glyph_t *glyph(int fi, uint32_t cp, const ui_font_t **from, int count)
{
    static const int fallback[] = { UI_F_LISTB, UI_F_LIST, UI_F_BODY };
    const ui_glyph_t *g = find_in(&ui_fonts[fi], cp);
    *from = &ui_fonts[fi];
    if (g) return g;
    for (unsigned k = 0; k < sizeof fallback / sizeof fallback[0]; k++) {
        g = find_in(&ui_fonts[fallback[k]], cp);
        if (g) { *from = &ui_fonts[fallback[k]]; return g; }
    }
    if (count) { g_missing++; g_missing_cp = cp; }
    return find_in(&ui_fonts[fi], '?');
}

static int adv4_of(int fi, uint32_t cp)
{
    const ui_font_t *f;
    const ui_glyph_t *g = glyph(fi, cp, &f, 0);
    return g ? g->adv4 : 0;
}

int ui_text_width(int font, const char *s)
{
    int w4 = 0;
    if (font < 0 || font >= UI_F_COUNT || !s) return 0;
    while (*s) w4 += adv4_of(font, ui_utf8_next(&s));
    return (w4 + 3) / 4;
}

int ui_max_advance(int font)
{
    int m = 0;
    if (font < 0 || font >= UI_F_COUNT) return 0;
    for (uint32_t c = 0x20; c < 0x7F; c++) { int a = adv4_of(font, c); if (a > m) m = a; }
    return (m + 3) / 4;
}

int ui_font_height(int font)
{
    if (font < 0 || font >= UI_F_COUNT) return 0;
    return ui_fonts[font].ascent + ui_fonts[font].descent;
}

static void draw_glyph(uint16_t *fb, box_t clip, const ui_font_t *f, const ui_glyph_t *g, int x, int base, uint16_t c)
{
    int gx = x + g->xo, gy = base + g->yo, rb = (g->w + 1) / 2;
    box_t gb = isect(clip, mkbox(gx, gy, g->w, g->h));
    const uint8_t *bits = f->bits + g->off;
    if (empty(gb)) return;
    for (int y = gb.y0; y < gb.y1; y++) {
        const uint8_t *row = bits + (y - gy) * rb;
        uint16_t *d = fb + y * UI_W;
        for (int xx = gb.x0; xx < gb.x1; xx++) {
            int i = xx - gx;
            unsigned a = (i & 1) ? (row[i >> 1] & 15) : (row[i >> 1] >> 4);
            if (!a) continue;
            d[xx] = a == 15 ? c : blend(d[xx], c, a4to32[a]);
        }
    }
}

/* one line from x (pen) on baseline `base`; cut with "…" when wider than maxw (maxw <= 0: never); returns pixels drawn
   (glyph area, for the statistics) */
static uint32_t draw_line(uint16_t *fb, box_t clip, int fi, int x, int base, uint16_t c, const char *s, int maxw)
{
    int x4 = x * 4, limit4 = maxw > 0 ? (x + maxw) * 4 : 0x7FFFFFFF, cut = 0, ell4 = 3 * adv4_of(fi, '.');
    uint32_t px = 0;
    if (maxw > 0 && ui_text_width(fi, s) > maxw) cut = 1;
    while (*s) {
        const ui_font_t *f;
        const char *next = s;
        uint32_t cp = ui_utf8_next(&next);
        const ui_glyph_t *g = glyph(fi, cp, &f, 1);
        if (!g) { s = next; continue; }
        if (cut && x4 + g->adv4 + ell4 > limit4) break;
        draw_glyph(fb, clip, f, g, x4 / 4, base, c);
        px += (uint32_t)g->w * g->h;
        x4 += g->adv4;
        s = next;
    }
    if (cut) {                                          /* "...": the Japanese font's U+2026 sits mid-line */
        const ui_font_t *f;
        const ui_glyph_t *g = glyph(fi, '.', &f, 1);
        for (int k = 0; k < 3 && g; k++, x4 += g->adv4) draw_glyph(fb, clip, f, g, x4 / 4, base, c);
    }
    return px;
}

static int baseline_in(int fi, int y, int h)
{
    return y + h / 2 + ui_fonts[fi].size * 3 / 8;
}

/* ------------------------------------------------------------------ word wrap */

static int is_wide(uint32_t cp) { return cp >= 0x2E80; }

/* the end (exclusive) of the line starting at s that fits w pixels; *next = where the next line starts.  chars: break
   between any two characters (a text where every character counts, never at blanks only) */
static const char *wrap_end(int fi, int w, const char *s, const char **next, int chars)
{
    int w4 = 0, lim4 = w * 4;
    const char *p = s, *brk = NULL, *brk_next = NULL;
    while (*p) {
        const char *q = p;
        uint32_t cp = ui_utf8_next(&q);
        int a = adv4_of(fi, cp);
        if (chars) {
            if (w4 + a > lim4 && p != s) { *next = p; return p; }
            w4 += a;
            p = q;
            continue;
        }
        if (cp == ' ') { brk = p; brk_next = q; }
        else if (is_wide(cp) && p != s) { brk = p; brk_next = p; }
        if (w4 + a > lim4 && p != s) {
            if (cp == ' ') { *next = q; return p; }
            if (brk && brk != s) {
                const char *n = brk_next;
                while (*n == ' ') n++;
                *next = n;
                return brk;
            }
            *next = p;                                  /* one word wider than the line: split it */
            return p;
        }
        w4 += a;
        p = q;
    }
    *next = p;
    return p;
}

static int wrap_lines(int font, int w, const char *s, int chars)
{
    int n = 0;
    if (!s || font < 0 || font >= UI_F_COUNT || w <= 0) return 0;
    if (!chars) while (*s == ' ') s++;
    while (*s) {
        const char *next;
        wrap_end(font, w, s, &next, chars);
        n++;
        if (next == s) break;
        s = next;
    }
    return n;
}

int ui_wrap_lines(int font, int w, const char *s) { return wrap_lines(font, w, s, 0); }

int ui_el_cut(const ui_el_t *e)
{
    if (e->type == UI_E_TEXT) return ui_text_width(e->font, e->text) > e->w;
    if (e->type == UI_E_WRAP) {
        int lh = e->val > 0 ? e->val : ui_font_height(e->font);
        return wrap_lines(e->font, e->w, e->text, e->align == UI_WRAP_CHARS) > e->h / lh;
    }
    return 0;
}

static uint32_t draw_wrap(uint16_t *fb, box_t clip, const ui_el_t *e)
{
    int lh = e->val > 0 ? e->val : ui_font_height(e->font), maxl = e->h / lh, line = 0, chars = e->align == UI_WRAP_CHARS;
    const char *s = e->text;
    uint32_t px = 0;
    if (!chars) while (*s == ' ') s++;
    while (*s && line < maxl) {
        char buf[UI_TEXT_MAX];
        const char *next, *end = wrap_end(e->font, e->w, s, &next, chars);
        size_t n = (size_t)(end - s);
        int last = !chars && line == maxl - 1 && *next;     /* by character: the box holds all of it, never "..." */
        if (n >= sizeof buf) n = sizeof buf - 1;
        memcpy(buf, s, n);
        buf[n] = 0;
        if (last) {                                     /* more text than lines: the rest goes, "…" says so */
            size_t m = strlen(next) < sizeof buf - n - 2 ? strlen(next) : sizeof buf - n - 2;
            buf[n] = ' ';
            memcpy(buf + n + 1, next, m);
            buf[n + 1 + m] = 0;
        }
        px += draw_line(fb, clip, e->font, e->x, baseline_in(e->font, e->y + line * lh, lh), e->c0, buf, last ? e->w : 0);
        line++;
        if (next == s) break;
        s = next;
    }
    return px;
}

/* ------------------------------------------------------------------ the elements */

static uint32_t draw_rect(uint16_t *fb, box_t b, const ui_el_t *e)
{
    uint32_t n = 0;
    for (int y = b.y0; y < b.y1; y++) {
        uint16_t *d = fb + y * UI_W;
        for (int x = b.x0; x < b.x1; x++) {
            int a = corner_cov(x - e->x, y - e->y, e->w, e->h, e->radius);
            if (a < 0) d[x] = e->c0;
            else if (a) d[x] = blend(d[x], e->c0, (unsigned)a);
            n++;
        }
    }
    return n;
}

static uint32_t draw_grad(uint16_t *fb, box_t b, const ui_el_t *e, int c0r, int c0g, int c0b, int c1r, int c1g, int c1b)
{
    int span = e->w + e->h - 2;
    uint32_t n = 0, inc;
    if (span < 1) span = 1;
    inc = (256u << 16) / (uint32_t)span;                /* no division per pixel (the SH-4 has no divide instruction) */
    for (int y = b.y0; y < b.y1; y++) {
        uint16_t *d = fb + y * UI_W;
        for (int x = b.x0; x < b.x1; x++) {
            int t = (int)(((uint32_t)((x - e->x) + (y - e->y)) * inc) >> 16);     /* 0..256 */
            if (t > 256) t = 256;
            int r = c0r * (256 - t) + c1r * t, g = c0g * (256 - t) + c1g * t, bl = c0b * (256 - t) + c1b * t;
            uint16_t c = dith(r, g, bl, bayer[y & 3][x & 3]);
            int a = corner_cov(x - e->x, y - e->y, e->w, e->h, e->radius);
            if (a < 0) d[x] = c;
            else if (a) d[x] = blend(d[x], c, (unsigned)a);
            n++;
        }
    }
    return n;
}

static uint32_t draw_grad_el(uint16_t *fb, box_t b, const ui_el_t *e)
{
    int r0, g0, b0, r1, g1, b1;
    unpack(e->c0, &r0, &g0, &b0);
    unpack(e->c1, &r1, &g1, &b1);
    return draw_grad(fb, b, e, r0, g0, b0, r1, g1, b1);
}

static uint32_t draw_image(uint16_t *fb, box_t b, const ui_el_t *e)
{
    uint32_t n = 0;
    if (!e->px) return draw_rect(fb, b, e);
    for (int y = b.y0; y < b.y1; y++) {
        uint16_t *d = fb + y * UI_W;
        const uint16_t *s = e->px + (y - e->y) * e->w;
        for (int x = b.x0; x < b.x1; x++) {
            int a = corner_cov(x - e->x, y - e->y, e->w, e->h, e->radius);
            uint16_t c = s[x - e->x];
            if (a < 0) d[x] = c;
            else if (a) d[x] = blend(d[x], c, (unsigned)a);
            n++;
        }
    }
    return n;
}

/* the placeholder tile's colours (mockup A's TILE list) */
static const uint8_t tile_pal[7][6] = {
    { 255, 122, 61, 150, 40, 90 }, { 66, 185, 214, 30, 60, 140 }, { 130, 200, 90, 20, 90, 80 }, { 190, 120, 240, 70, 30, 120 },
    { 245, 190, 60, 170, 70, 20 }, { 240, 100, 140, 100, 30, 70 }, { 120, 140, 170, 40, 50, 80 },
};

static uint32_t draw_tile(uint16_t *fb, box_t b, const ui_el_t *e)
{
    const uint8_t *p = tile_pal[e->key % 7];
    uint32_t n = draw_grad(fb, b, e, p[0], p[1], p[2], p[3], p[4], p[5]);
    /* a ring through the top right corner, as the mockup's art */
    float cx = (float)e->w * 0.85f, cy = (float)e->h * 0.15f, R = (float)e->w * 0.40f, half = (float)(e->w / 40 > 2 ? e->w / 40 : 2) * 0.5f;
    char t[UI_TEXT_MAX];
    char *paren;
    int lh = 21, lines, ty;
    box_t inner = isect(b, mkbox(e->x, e->y, e->w, e->h));
    for (int y = inner.y0; y < inner.y1; y++) {
        uint16_t *d = fb + y * UI_W;
        for (int x = inner.x0; x < inner.x1; x++) {
            float dx = (float)(x - e->x) + 0.5f - cx, dy = (float)(y - e->y) + 0.5f - cy;
            float dist = sqrtf(dx * dx + dy * dy), cov = half + 0.5f - fabsf(dist - R);
            int ca = corner_cov(x - e->x, y - e->y, e->w, e->h, e->radius);
            if (cov <= 0.0f || ca == 0) continue;
            if (cov > 1.0f) cov = 1.0f;
            if (ca > 0) cov = cov * (float)ca / 32.0f;
            d[x] = blend(d[x], UI_C_WHITE, (unsigned)(cov * 32.0f + 0.5f));
        }
    }
    /* the title in white at the bottom left, without a "(Disc 1)" style tail, at most 3 lines */
    snprintf(t, sizeof t, "%s", e->text);
    paren = strstr(t, " (");
    if (paren && paren != t) *paren = 0;
    lines = ui_wrap_lines(UI_F_LISTB, e->w - 16, t);
    if (lines > 3) lines = 3;
    if (lines < 1) return n;
    ty = e->y + e->h - 10 - lines * lh;
    {
        ui_el_t w;
        memset(&w, 0, sizeof w);
        w.type = UI_E_WRAP;
        w.font = UI_F_LISTB;
        w.x = (int16_t)(e->x + 9);
        w.y = (int16_t)ty;
        w.w = (int16_t)(e->w - 16);
        w.h = (int16_t)(lines * lh);
        w.val = (int16_t)lh;
        w.c0 = UI_C_WHITE;
        snprintf(w.text, sizeof w.text, "%s", t);
        draw_wrap(fb, isect(b, mkbox(e->x, e->y, e->w, e->h)), &w);
    }
    return n;
}

static int key_disc(const char *k) { return k[0] && !k[1] && strchr("ABXY", k[0]) != NULL; }

int ui_key_width(const char *key)
{
    return key_disc(key) ? 22 : ui_text_width(UI_F_KEY, key) + 16;
}

static uint32_t draw_key(uint16_t *fb, box_t b, const ui_el_t *e)
{
    ui_el_t shape = *e;
    uint32_t n;
    int tw = ui_text_width(UI_F_KEY, e->text);
    if (key_disc(e->text)) {
        shape.c0 = e->text[0] == 'A' ? UI_C_PAD_A : e->text[0] == 'B' ? UI_C_PAD_B : e->text[0] == 'X' ? UI_C_PAD_X : UI_C_PAD_Y;
        shape.radius = (uint8_t)(e->h / 2);
    } else {
        shape.y = (int16_t)(e->y + 1);
        shape.h = (int16_t)(e->h - 2);
        shape.c0 = UI_C_PILL;
        shape.radius = (uint8_t)(shape.h / 2);
    }
    n = draw_rect(fb, isect(b, mkbox(shape.x, shape.y, shape.w, shape.h)), &shape);
    draw_line(fb, isect(b, mkbox(e->x, e->y, e->w, e->h)), UI_F_KEY, e->x + (e->w - tw) / 2, baseline_in(UI_F_KEY, e->y, e->h) + 1,
              UI_C_WHITE, e->text, 0);
    return n;
}

static uint32_t draw_bar(uint16_t *fb, box_t b, const ui_el_t *e)
{
    ui_el_t t = *e;
    uint32_t n;
    int fw = (int)((long)e->w * (e->val < 0 ? 0 : e->val > 1000 ? 1000 : e->val) / 1000);
    t.c0 = e->c1;
    t.radius = (uint8_t)(e->h / 2);
    n = draw_rect(fb, b, &t);
    if (fw > 0) {
        if (fw < e->h) fw = e->h;
        t.w = (int16_t)fw;
        t.c0 = UI_C_SEL0;
        t.c1 = UI_C_SEL1;
        n += draw_grad_el(fb, isect(b, mkbox(t.x, t.y, t.w, t.h)), &t);
    }
    return n;
}

static uint32_t draw_el(ui_ctx_t *c, box_t clip, const ui_el_t *e)
{
    box_t b = isect(clip, mkbox(e->x, e->y, e->w, e->h));
    uint32_t g;
    if (empty(b)) return 0;
    switch (e->type) {
    case UI_E_RECT: return draw_rect(c->fb, b, e);
    case UI_E_GRAD: return draw_grad_el(c->fb, b, e);
    case UI_E_IMAGE: return draw_image(c->fb, b, e);
    case UI_E_TILE: return draw_tile(c->fb, b, e);
    case UI_E_KEY: return draw_key(c->fb, b, e);
    case UI_E_BAR: return draw_bar(c->fb, b, e);
    case UI_E_TEXT: {
        int tw = ui_text_width(e->font, e->text), x = e->x;
        if (e->align == UI_AL_RIGHT && tw < e->w) x = e->x + e->w - tw;
        else if (e->align == UI_AL_CENTER && tw < e->w) x = e->x + (e->w - tw) / 2;
        g = draw_line(c->fb, b, e->font, x, baseline_in(e->font, e->y, e->h), e->c0, e->text, e->w);
        c->st_glyph_px += g;
        return 0;
    }
    case UI_E_WRAP:
        g = draw_wrap(c->fb, b, e);
        c->st_glyph_px += g;
        return 0;
    default: return 0;
    }
}

/* ------------------------------------------------------------------ building */

void ui_view_begin(ui_view_t *v, int bg)
{
    memset(v, 0, sizeof *v);
    v->bg = bg;
}

ui_el_t *ui_add(ui_view_t *v, int type, int x, int y, int w, int h)
{
    ui_el_t *e;
    if (v->n >= UI_EL_MAX || w <= 0 || h <= 0) return NULL;
    e = &v->el[v->n++];
    e->type = (uint8_t)type;
    e->x = (int16_t)x;
    e->y = (int16_t)y;
    e->w = (int16_t)w;
    e->h = (int16_t)h;
    return e;
}

void ui_add_rect(ui_view_t *v, int x, int y, int w, int h, int radius, uint16_t c)
{
    ui_el_t *e = ui_add(v, UI_E_RECT, x, y, w, h);
    if (e) { e->radius = (uint8_t)radius; e->c0 = c; }
}

void ui_add_grad(ui_view_t *v, int x, int y, int w, int h, int radius, uint16_t c0, uint16_t c1)
{
    ui_el_t *e = ui_add(v, UI_E_GRAD, x, y, w, h);
    if (e) { e->radius = (uint8_t)radius; e->c0 = c0; e->c1 = c1; }
}

static void set_text(ui_el_t *e, const char *t)
{
    size_t n = strlen(t ? t : "");
    if (n >= sizeof e->text) {                          /* never cut inside a UTF-8 sequence */
        n = sizeof e->text - 1;
        while (n && ((unsigned char)t[n] & 0xC0) == 0x80) n--;
    } else if (n) {
        /* a text an earlier buffer cut inside its last character (a long translation): that character goes, instead of
           a U+FFFD box at the end */
        size_t k = n;
        unsigned char c;
        while (k && n - k < 3 && ((unsigned char)t[k - 1] & 0xC0) == 0x80) k--;
        c = k ? (unsigned char)t[k - 1] : 0;
        if (c >= 0xC0 && n - (k - 1) < (size_t)((c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4)) n = k - 1;
    }
    memcpy(e->text, t ? t : "", n);
    e->text[n] = 0;
}

void ui_add_text(ui_view_t *v, int font, int x, int y, int w, int h, uint16_t c, int align, const char *text)
{
    ui_el_t *e;
    if (!text || !text[0]) return;
    e = ui_add(v, UI_E_TEXT, x, y, w, h);
    if (e) { e->font = (uint8_t)font; e->c0 = c; e->align = (uint8_t)align; set_text(e, text); }
}

void ui_add_wrap(ui_view_t *v, int font, int x, int y, int w, int h, int line_h, uint16_t c, const char *text)
{
    ui_el_t *e;
    if (!text || !text[0]) return;
    e = ui_add(v, UI_E_WRAP, x, y, w, h);
    if (e) { e->font = (uint8_t)font; e->c0 = c; e->val = (int16_t)line_h; set_text(e, text); }
}

void ui_add_wrap_chars(ui_view_t *v, int font, int x, int y, int w, int h, int line_h, uint16_t c, const char *text)
{
    ui_add_wrap(v, font, x, y, w, h, line_h, c, text);
    if (v->n && v->el[v->n - 1].type == UI_E_WRAP && text && text[0]) v->el[v->n - 1].align = UI_WRAP_CHARS;
}

void ui_add_image(ui_view_t *v, int x, int y, int w, int h, int radius, const uint16_t *px, uint32_t key)
{
    ui_el_t *e = ui_add(v, UI_E_IMAGE, x, y, w, h);
    if (e) { e->radius = (uint8_t)radius; e->px = px; e->key = key; e->c0 = UI_C_PANEL2; }
}

void ui_add_tile(ui_view_t *v, int x, int y, int w, int h, const char *title)
{
    ui_el_t *e = ui_add(v, UI_E_TILE, x, y, w, h);
    if (e) { e->radius = 10; e->key = ui_hash(title); set_text(e, title); }
}

int ui_add_hint_font(ui_view_t *v, int x, int y, const char *key, const char *label, uint16_t ink, int font)
{
    int kw = ui_key_width(key), lw;
    ui_el_t *e = ui_add(v, UI_E_KEY, x, y, kw, 22);
    if (e) set_text(e, key);
    x += kw + 6;
    lw = ui_text_width(font, label);
    ui_add_text(v, font, x, y, lw + 2, 22, ink, UI_AL_LEFT, label);
    return x + lw + 18;
}

int ui_add_hint(ui_view_t *v, int x, int y, const char *key, const char *label, uint16_t ink)
{
    return ui_add_hint_font(v, x, y, key, label, ink, UI_F_BODY);
}

int ui_hint_width(const char *key, const char *label, int font)
{
    return ui_key_width(key) + 6 + ui_text_width(font, label) + 18;
}

void ui_add_bar(ui_view_t *v, int x, int y, int w, int h, int permille)
{
    ui_el_t *e = ui_add(v, UI_E_BAR, x, y, w, h);
    if (e) { e->val = (int16_t)permille; e->c1 = UI_C_PANEL2; }
}

uint32_t ui_hash(const char *s)
{
    uint32_t h = 2166136261u;
    while (s && *s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h;
}

/* ------------------------------------------------------------------ presenting */

void ui_init(ui_ctx_t *c, uint16_t *fb, ui_flush_fn flush, void *flush_ctx)
{
    memset(c, 0, sizeof *c);
    c->fb = fb;
    c->flush = flush;
    c->flush_ctx = flush_ctx;
    c->font_notice = ui_font_notice;
}

void ui_invalidate(ui_ctx_t *c) { c->have_prev = 0; }

static void add_dirty(ui_ctx_t *c, int x, int y, int w, int h)
{
    box_t b = isect(mkbox(x, y, w, h), mkbox(0, 0, UI_W, UI_H));
    if (empty(b)) return;
    for (;;) {
        int merged = 0;
        for (int i = 0; i < c->nd; i++) {
            ui_rect_t *d = &c->dirty[i];
            /* overlapping or within 8 px: one rectangle (fewer flushes, little extra area) */
            if (b.x0 <= d->x + d->w + 8 && d->x <= b.x1 + 8 && b.y0 <= d->y + d->h + 8 && d->y <= b.y1 + 8) {
                box_t u = { b.x0 < d->x ? b.x0 : d->x, b.y0 < d->y ? b.y0 : d->y,
                            b.x1 > d->x + d->w ? b.x1 : d->x + d->w, b.y1 > d->y + d->h ? b.y1 : d->y + d->h };
                b = u;
                c->dirty[i] = c->dirty[--c->nd];
                merged = 1;
                break;
            }
        }
        if (!merged) break;
    }
    if (c->nd == UI_DIRTY_MAX) {                        /* full: fold into the first */
        ui_rect_t *d = &c->dirty[0];
        box_t u = { b.x0 < d->x ? b.x0 : d->x, b.y0 < d->y ? b.y0 : d->y,
                    b.x1 > d->x + d->w ? b.x1 : d->x + d->w, b.y1 > d->y + d->h ? b.y1 : d->y + d->h };
        d->x = (int16_t)u.x0; d->y = (int16_t)u.y0; d->w = (int16_t)(u.x1 - u.x0); d->h = (int16_t)(u.y1 - u.y0);
        return;
    }
    c->dirty[c->nd].x = (int16_t)b.x0;
    c->dirty[c->nd].y = (int16_t)b.y0;
    c->dirty[c->nd].w = (int16_t)(b.x1 - b.x0);
    c->dirty[c->nd].h = (int16_t)(b.y1 - b.y0);
    c->nd++;
}

static int el_equal(const ui_el_t *a, const ui_el_t *b)
{
    /* the text only up to its end: the bytes after it are zero in both (ui_view_begin, set_text) */
    return !memcmp(a, b, sizeof *a);
}

int ui_present(ui_ctx_t *c, const ui_view_t *v)
{
    int n = v->n > c->prev.n ? v->n : c->prev.n, rects;
    c->nd = 0;
    c->st_rects = c->st_fill_px = c->st_el_px = c->st_glyph_px = c->st_flush_px = 0;
    c->st_presents++;
    if (!c->have_prev || v->bg != c->prev.bg) add_dirty(c, 0, 0, UI_W, UI_H);
    else
        for (int i = 0; i < n; i++) {
            const ui_el_t *a = i < c->prev.n ? &c->prev.el[i] : NULL, *b = i < v->n ? &v->el[i] : NULL;
            if (a && b && el_equal(a, b)) continue;
            if (a) add_dirty(c, a->x, a->y, a->w, a->h);
            if (b) add_dirty(c, b->x, b->y, b->w, b->h);
        }
    for (int k = 0; k < c->nd; k++) {
        ui_rect_t *d = &c->dirty[k];
        box_t b = mkbox(d->x, d->y, d->w, d->h);
        fill_bg(c->fb, v->bg, b);
        c->st_fill_px += (uint32_t)d->w * d->h;
        for (int i = 0; i < v->n; i++) c->st_el_px += draw_el(c, b, &v->el[i]);
        if (c->flush) c->flush(c->flush_ctx, c->fb, d->x, d->y, d->w, d->h);
        c->st_flush_px += (uint32_t)d->w * d->h;
    }
    rects = c->nd;
    c->st_rects = (uint32_t)rects;
    if (&c->prev != v) memcpy(&c->prev, v, sizeof *v);
    c->have_prev = 1;
    return rects;
}

void ui_paint_line(ui_ctx_t *c, int bg, int x, int y, int w, int h, int font, uint16_t color, const char *text)
{
    box_t b = isect(mkbox(x, y, w, h), mkbox(0, 0, UI_W, UI_H));
    if (empty(b) || !c->fb) return;
    fill_bg(c->fb, bg, b);
    if (text && text[0]) draw_line(c->fb, b, font, x, baseline_in(font, y, h), color, text, w);
    if (c->flush) c->flush(c->flush_ctx, c->fb, b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0);
}
