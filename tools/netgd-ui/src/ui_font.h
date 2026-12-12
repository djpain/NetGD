/* The pre-rendered font atlas (ui_font_data.c is written by fonts/gen_font.py; do not edit it by hand).
   Each glyph: 4-bit coverage, rows from the top, two pixels a byte (high nibble first), rows padded to whole bytes. */
#ifndef NETGD_UI_FONT_H
#define NETGD_UI_FONT_H
#include <stdint.h>

typedef struct {
    uint16_t cp;                /* Unicode code point (the BMP only) */
    uint8_t w, h;               /* bitmap size */
    int8_t xo, yo;              /* bitmap's left edge from the pen, top edge from the baseline (negative = above) */
    uint8_t adv4;               /* advance in quarter pixels */
    uint8_t pad_;
    uint32_t off;               /* first byte in the font's bits */
} ui_glyph_t;

typedef struct {
    int16_t size, ascent, descent;
    uint16_t n;                 /* glyphs, sorted by cp */
    const ui_glyph_t *g;
    const uint8_t *bits;
} ui_font_t;

extern const ui_font_t ui_fonts[];
extern const char ui_font_notice[];     /* the font's copyright and licence (SIL OFL 1.1), kept in the binaries */
extern const int ui_font_count;

#endif
