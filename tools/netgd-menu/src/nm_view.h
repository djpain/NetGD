/* The screen of netgd-menu in the new look (mockup A, docs/design/ui-a.md): the view (tools/netgd-ui) of one frame of the
   UI core.  The core's 53 x 20 text grid stays the source of truth (the host tests read it): the game list and the detail
   panel come from the core's list, cursor and box art; every other screen is the grid's rows, with the Japanese of the
   fixed texts a table knows (nm_view.c) and the English of the rest, so nothing the grid says is left out.
   Portable C, host-tested (menu_host shot: / test/run_tests.py). */
#ifndef NM_VIEW_H
#define NM_VIEW_H
#include "ui.h"
#include "nm.h"
#include "nm_screen.h"

struct nm_ui;

typedef struct {
    int top;                    /* the first list row shown (the view shows 7 rows, the grid 15) */
    int last_cursor;            /* the cursor of the last list view: a jump of a whole page moves the window by a page */
    /* what the last view was built from (nm_view_update): the grid and the few things the grid does not show */
    int valid;
    nm_screen_t scr;
    int state, cursor, art_state, net_starting, scan_next, count;  /* the scan: titles of rows the grid's page does not show */
    int english;                /* the language it was built in (nm_ui_english) */
    uint32_t order_gen;         /* nm_order_t.gen it was built from (R278) */
    char art_folder[NM_FOLDER_MAX + 1];
} nm_view_state_t;

#define NM_VIEW_ROWS NM_PAGE_ROWS   /* list rows on the screen = the page step of Left / Right, L / R (nm.h) */

void nm_view_build(nm_view_state_t *vs, const struct nm_ui *ui, ui_view_t *v);
/* nm_view_build only when the frame differs from the one the last view was built from (the grid, the state, the cursor,
   the box art); 0 = unchanged, v left as it was.  The menu presents 60 frames a second, most of them the same. */
int nm_view_update(nm_view_state_t *vs, const struct nm_ui *ui, ui_view_t *v);
/* the Japanese of one English text of the menu ("" stays ""): what the view shows for it */
void nm_view_tr(const char *en, char *out, size_t n);

#endif
