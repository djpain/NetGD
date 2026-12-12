/* The DC screen of netgd-mgr in the new look (mockup A, docs/design/ui-a.md): the view (tools/netgd-ui) of what
   mgr_ui_render drew.  The core keeps drawing its text rows (mgr_plat_draw) and the end-of-session notice
   (mgr_plat_banner): the host tests read those; this builder lays the same texts out as cards, hints and log lines, with
   the Japanese of the fixed texts a table knows and the English of the rest (the PC's questions, notes with values), so
   nothing the rows say is left out.  Portable C, host-tested (the test route /api/test/shot). */
#ifndef MGR_VIEW_H
#define MGR_VIEW_H
#include "ui.h"
#include "mgr.h"

#define MGR_VIEW_ROWS 18

typedef struct {
    char rows[MGR_VIEW_ROWS][MGR_UI_COLS + 1];  /* as mgr_plat_draw got them (row MGR_HB_ROW: the heartbeat when hb_on) */
    char prompt[MGR_PROMPT_LEN];                /* the waiting approval's whole question (mgr_plat_prompt; "" = none) */
    int banner, jp;                             /* the end-of-session notice is up (mgr_plat_banner) */
    char big[2][24];
    char small[5][MGR_UI_COLS + 1];
    int hb_on;                                  /* g_hb_on: rows 15..17 are heartbeat, network log, VMU row */
    int hb_external;                            /* KOS: the heartbeat thread paints its line itself (mgr_view_hb_box):
                                                   the view keeps the box free */
} mgr_view_in_t;

/* the heartbeat's box: on the plain background in every layout, so that a thread can paint it alone (ui_paint_line) */
#define MGR_VIEW_HB_X UI_MX
#define MGR_VIEW_HB_Y UI_HINT2_Y
#define MGR_VIEW_HB_W (UI_W - 2 * UI_MX)
#define MGR_VIEW_HB_H 22

void mgr_view_build(const mgr_view_in_t *in, ui_view_t *v);
/* the Japanese of one English text of the Manager (what the view shows for it) */
void mgr_view_tr(const char *en, char *out, size_t n);

/* the local VMU backup screen (mgr_vmul_view.c): its view when row 0 is its (1), else 0; the main screen's hint for it */
int mgr_vmul_view(const mgr_view_in_t *in, ui_view_t *v);
void mgr_vmul_main_hint(const mgr_view_in_t *in, ui_view_t *v);
void mgr_vmul_view_tr(const char *en, char *out, size_t n);

#endif
