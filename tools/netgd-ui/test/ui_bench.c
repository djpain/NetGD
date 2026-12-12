/* What the renderer repaints for the frames that matter for speed, on the host: the pixels it fills, draws and flushes
   per present (ui_ctx_t's statistics), and the PC's time for reference.  The Dreamcast's cost is estimated from these
   counts (docs/design/ui-a.md "Speed"); this program does not run on the Dreamcast.
     cc -O2 -I../src -I../../netgd-mgr/src ui_bench.c ../src/ui_render.c ../src/ui_tr.c ../src/ui_font_data.c ../../netgd-mgr/src/mgr_view.c -lm -o ui_bench
   Scenarios (netgd-mgr, the screen during an SD PUT, rows as mgr_ui_render draws them):
     first      the first frame (everything)
     countdown  the SD session's seconds left changed (once a second)
     request    the last request changed (each request: about one per 1 MiB range during a PUT)
     hb         the heartbeat line (its own thread, every 500 ms: ui_paint_line)
     approval   a VMU question appears (the layout below it moves) */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "ui.h"
#include "mgr_view.h"

static uint16_t fb[UI_W * UI_H];
static ui_ctx_t ctx;
static ui_view_t view;
static mgr_view_in_t in;
static uint32_t flushed;

static void flush(void *c, const uint16_t *src, int x, int y, int w, int h)
{
    (void)c; (void)src; (void)x; (void)y;
    flushed += (uint32_t)(w * h);
}

static void row(int r, const char *t) { snprintf(in.rows[r], sizeof in.rows[r], "%s", t); }

static void frame(const char *name)
{
    clock_t t0 = clock();
    int reps = 200;
    mgr_view_build(&in, &view);
    ui_present(&ctx, &view);
    printf("%-10s rects=%u fill=%6u el=%6u glyph=%6u flush=%6u", name, (unsigned)ctx.st_rects, (unsigned)ctx.st_fill_px,
           (unsigned)ctx.st_el_px, (unsigned)ctx.st_glyph_px, (unsigned)ctx.st_flush_px);
    /* the PC's time for one build + full repaint of this view (reference only) */
    for (int i = 0; i < reps; i++) { ui_invalidate(&ctx); mgr_view_build(&in, &view); ui_present(&ctx, &view); }
    printf("   (PC: full repaint %.2f ms)\n", (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC / reps);
    /* leave the context as after the measured frame */
}

int main(void)
{
    ui_init(&ctx, fb, flush, NULL);
    in.hb_on = 1;
    in.hb_external = 1;
    row(0, "DC Toolbox - SD / VMU Manager 0.1.0  (standalone)");
    row(1, "http://192.168.10.2/   00:d0:f1:03:14:15");
    row(2, "PC: 192.168.10.1");
    row(3, "SD session: ARMED (600s left)");
    row(4, "last: PUT /api/sd/file 200");
    row(5, "SD session armed");
    row(12, "START: allow all this boot [off]");
    row(13, "hold X 2 s: release the PC (the next one owns)");
    row(14, "hold Y 1 s: back to the DC Toolbox menu");
    row(16, "net: listening on port 80");
    row(17, "VMU: A1");
    frame("first");
    row(3, "SD session: ARMED (599s left)");
    frame("countdown");
    row(4, "last: PUT /api/sd/file 201");
    frame("request");
    {
        clock_t t0 = clock();
        flushed = 0;
        for (int i = 0; i < 1000; i++)
            ui_paint_line(&ctx, UI_BG_NAVY, MGR_VIEW_HB_X, MGR_VIEW_HB_Y, MGR_VIEW_HB_W, MGR_VIEW_HB_H, UI_F_SMALL, UI_C_FAINT,
                          "U12d A34a W56w H78h 90i 12i 34i r1234 56789K t1234");
        printf("%-10s flush=%6u per line   (PC: %.3f ms)\n", "hb", flushed / 1000, (double)(clock() - t0) / CLOCKS_PER_SEC);
    }
    row(7, "APPROVAL NEEDED (60 s left):");
    row(8, "Write to VMU a1 file TESTSAVE (4 blocks)?");
    row(10, "A: approve    B: deny    (no answer = deny)");
    frame("approval");
    printf("missing glyphs: %d\n", ui_glyph_missing());
    return ui_glyph_missing() != 0;
}
