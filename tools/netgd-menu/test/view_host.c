/* The host side of the new look (nm_view.h, tools/netgd-ui): every frame's view is built and presented into a RAM back buffer
   exactly as on the Dreamcast (only what changed is repainted), so the host tests run the view builder and the renderer on
   every screen they reach.  Screenshots (PPM, 640 x 480): with NM_SHOT_DIR set, the script event shot:NAME writes
   NAME.ppm of the last frame; NM_SHOT_ALL=1 also writes every frame whose view differs from the one before (auto_NNN.ppm),
   which catches the screens drawn inside blocking calls (network start, transfer, the force question).
   NM_UI_STATS=1 prints a UI_STATS line per present (what the renderer repainted). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nm_ui.h"
#include "nm_view.h"
#include "plat_host.h"
#include "ui.h"

static uint16_t fb[UI_W * UI_H];
static ui_ctx_t ctx;
static int ctx_ready;
static nm_view_state_t vs;
static ui_view_t cur, last_auto;
static int have_auto, auto_n;
int nm_host_view_frames;
uint32_t nm_host_view_max_flush;       /* the largest repaint of one present (pixels) */

static void write_ppm(const char *name)
{
    const char *dir = getenv("NM_SHOT_DIR");
    char path[1024];
    FILE *f;
    if (!dir || !dir[0]) return;
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    f = fopen(path, "wb");
    if (!f) { printf("SHOT cannot write %s\n", path); return; }
    fprintf(f, "P6\n%d %d\n255\n", UI_W, UI_H);
    for (int i = 0; i < UI_W * UI_H; i++) {
        uint16_t c = fb[i];
        unsigned char px[3] = { (unsigned char)(((c >> 11) & 31) * 255 / 31), (unsigned char)(((c >> 5) & 63) * 255 / 63),
                                (unsigned char)((c & 31) * 255 / 31) };
        fwrite(px, 1, 3, f);
    }
    fclose(f);
    printf("SHOT %s missing=%d last=U+%04X\n", name, ui_glyph_missing(), (unsigned)ui_glyph_missing_last());
}

void nm_plat_view(const struct nm_ui *ui)
{
    if (!ctx_ready) { ui_init(&ctx, fb, NULL, NULL); ctx_ready = 1; }
    if (!nm_view_update(&vs, ui, &cur)) return;    /* as on the Dreamcast: an unchanged frame is not built again */
    ui_present(&ctx, &cur);
    nm_host_view_frames++;
    if (ctx.st_flush_px > nm_host_view_max_flush && ctx.st_presents > 1) nm_host_view_max_flush = ctx.st_flush_px;
    if (getenv("NM_UI_STATS"))
        printf("UI_STATS rects=%u fill=%u el=%u glyph=%u flush=%u n=%d\n", (unsigned)ctx.st_rects, (unsigned)ctx.st_fill_px,
               (unsigned)ctx.st_el_px, (unsigned)ctx.st_glyph_px, (unsigned)ctx.st_flush_px, cur.n);
    if (getenv("NM_SHOT_ALL") && (!have_auto || memcmp(&cur, &last_auto, sizeof cur))) {
        char name[32];
        snprintf(name, sizeof name, "auto_%03d", auto_n++);
        write_ppm(name);
        last_auto = cur;
        have_auto = 1;
    }
}

void nm_host_shot(const char *name)
{
    write_ppm(name);
}

/* "VIEW" line for the tests: the elements' texts of the last frame (UTF-8), and the missing glyphs */
void nm_host_view_dump(void)
{
    printf("VIEW n=%d missing=%d frames=%d\n", cur.n, ui_glyph_missing(), nm_host_view_frames);
    for (int i = 0; i < cur.n; i++)
        if (cur.el[i].text[0]) printf("V%02d|%d|%d,%d|%s\n", i, cur.el[i].type, cur.el[i].x, cur.el[i].y, cur.el[i].text);
    printf("VEND\n");
}
