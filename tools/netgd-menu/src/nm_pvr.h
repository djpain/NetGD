/* A streaming decoder of Dreamcast PVR textures (0GDTEX.PVR, the disc picture GDmenu shows), into the 128 x 128 RGB565
   picture of the list's art panel (nm_art.h).  Pure code: no I/O, no allocation; every value from the file is checked.

   File:  [ "GBIX" u32 len, len bytes ]  "PVRT" u32 len, u8 pixel format, u8 data format, u16 0, u16 width, u16 height, data
   Pixel formats: 0 ARGB1555, 1 RGB565, 2 ARGB4444 (alpha is blended onto the panel colour, NM_PVR_BG_*).
   Data formats:  0x01 square twiddled, 0x02 square twiddled + mipmaps, 0x03 VQ, 0x04 VQ + mipmaps, 0x09 rectangle,
                  0x0B stride (a rectangle in the file).  Anything else (palettes, YUV, small VQ, twiddled rectangles,
                  the 0x12 mipmap variant) is refused: the panel keeps its generated tile.
   Square sides are powers of two (1..1024 with mipmaps, else ..512); a rectangle is 1..1024 a side.  With mipmaps the level
   of 128 (or the whole texture when smaller) is read, so a 512 or 1024 mipmapped picture costs what a 128 one does.
   Larger levels are box-filtered (an aligned 2^k block is contiguous in twiddled order); smaller ones are enlarged;
   a rectangle is point-sampled into the largest centred box of its aspect ratio (the rest is the panel colour).

   Use: nm_pvr_head on the first bytes of the file (the whole header must be there: the first 2048 bytes, or the whole file
   when shorter), then nm_pvr_feed with the file's bytes in increasing order from d->lo up to d->hi (bytes outside are
   ignored; the same bytes again are ignored).  Nothing here has run on a Dreamcast. */
#ifndef NM_PVR_H
#define NM_PVR_H
#include <stdint.h>

#define NM_PVR_OUT       128
#define NM_PVR_MAXREAD   (640u * 1024u)     /* the most bytes of a file the decoder will ask for */
#define NM_PVR_GBIX_MAX  1024u              /* a longer GBIX chunk is refused (the header must sit in the first sector) */

/* the panel colour (netgd-ui UI_C_PANEL, RGB 28, 36, 60) that transparent pixels show */
#define NM_PVR_BG_R 28
#define NM_PVR_BG_G 36
#define NM_PVR_BG_B 60

enum { NM_PVR_ARGB1555 = 0, NM_PVR_RGB565 = 1, NM_PVR_ARGB4444 = 2 };
enum { NM_PVR_TWID = 0x01, NM_PVR_TWID_MIP = 0x02, NM_PVR_VQ = 0x03, NM_PVR_VQ_MIP = 0x04, NM_PVR_RECT = 0x09,
       NM_PVR_STRIDE = 0x0B };

typedef struct {
    int pixfmt, datfmt;
    uint32_t w, h;              /* the texture */
    uint32_t lv;                /* the side of the square level decoded */
    int vq, rect;
    uint32_t cb_off;            /* VQ: file offset of the 2048-byte codebook */
    uint32_t data_off, data_len;/* file offset and length of the texels (or VQ indexes) decoded */
    uint32_t lo, hi;            /* the file bytes the decoder needs: [lo, hi) */
    /* streaming */
    uint32_t next;              /* the next file offset expected */
    uint32_t n;                 /* texels (or indexes) done */
    uint8_t part;               /* the first byte of a texel cut by a chunk boundary */
    uint32_t sr, sg, sb, sc;    /* the box being summed */
    uint32_t rx, ry;            /* rectangle: the texel's place */
    uint32_t dx, dy, dw, dh;    /* rectangle: where it goes */
    uint32_t oy0;               /* rectangle: the first output row whose sample row is >= ry */
    int done;
    uint8_t cb[2048];
} nm_pvr_t;

/* The header from the first `n` bytes of a file of `fsize` bytes.  0 = a picture this decodes (d->lo, d->hi set; `out`,
   128 x 128, is filled with the panel colour), -1 = not one (unknown format, a size out of range, a file too short). */
int nm_pvr_head(nm_pvr_t *d, const uint8_t *b, uint32_t n, uint32_t fsize, uint16_t *out);
/* `n` bytes of the file from offset `off` (in increasing order; overlaps and bytes outside [lo, hi) are fine).
   1 = the picture in `out` is complete, 0 = more is needed, -1 = a gap (bytes skipped: a caller bug). */
int nm_pvr_feed(nm_pvr_t *d, uint32_t off, const uint8_t *b, uint32_t n, uint16_t *out);

/* the twiddled index -> (x, y) of the PowerVR (bit 0 is y's bit 0, bit 1 x's bit 0, ...) */
void nm_pvr_untwiddle(uint32_t i, uint32_t *x, uint32_t *y);

#endif
