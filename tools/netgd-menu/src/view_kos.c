/* KOS: the menu's frames in the new look (nm_view.c + tools/netgd-ui).  The view is presented into a RAM back buffer
   (only the rectangles that changed are repainted) and those rectangles are copied to the frame buffer.  Nothing here reads
   the boot ROM (the font atlas is in RAM): the old screen drew with the BIOS font (bfont), whose ROM shares the G1 bus with
   the drive.  plat_kos.c's grid drawing is off in this build (NM_VIEW); netgd-t2 still uses it.  NOT run on hardware. */
#include <string.h>
#include <kos.h>
#include <dc/video.h>
#include "nm_ui.h"
#include "nm_plat.h"
#include "nm_view.h"
#include "ui.h"

static uint16_t fb[UI_W * UI_H] __attribute__((aligned(32)));      /* 600 KiB */
static ui_ctx_t ctx;
static ui_view_t view;
static nm_view_state_t vs;
static int ready;

static void flush(void *c, const uint16_t *src, int x, int y, int w, int h)
{
    (void)c;
    for (int r = y; r < y + h; r++) memcpy(vram_s + r * UI_W + x, src + r * UI_W + x, (size_t)w * 2);
}

void nm_plat_view(const struct nm_ui *ui)
{
    if (!ready) { ui_init(&ctx, fb, flush, NULL); ready = 1; }
    if (nm_view_update(&vs, ui, &view)) ui_present(&ctx, &view);       /* most frames are the same: nothing to do */
}
