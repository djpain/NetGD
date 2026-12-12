/* The order the list is SHOWN in (DC TOOLBOX plan stage 2, LOG R278).

   nm_list_t.items stays in the scan's order (numbered folders by number, then named folders by name: nm_scan walks it by
   index and its removals shift it).  The rows on the screen are a separate array built from it:
     - favourites first (pinned on top), then the rest;
     - inside each part: NM_SORT_NUMBER = the list's own order, NM_SORT_NAME = the title (ASCII, case-insensitive), the
       list's order between equal titles.
   It is rebuilt whenever something it depends on changes (a scan step: titles, states, removals; a favourite; the sort
   mode).  The UI keeps its cursor on the same folder across a rebuild (cursor_folder).  Portable C, no I/O. */
#ifndef NM_ORDER_H
#define NM_ORDER_H
#include <stdint.h>
#include "nm.h"
#include "nm_list.h"
#include "nm_store.h"

typedef struct {
    int count;                          /* rows */
    uint32_t gen;                       /* +1 at every build (the view rebuilds) */
    int pinned;                         /* the first `pinned` rows are favourites */
    int16_t item[NM_MAX_GAMES];         /* row -> list index */
    int16_t row[NM_MAX_GAMES];          /* list index -> row (-1: not shown) */
    uint8_t fav[NM_MAX_GAMES];          /* row -> 1 when it is a favourite */
} nm_order_t;

/* the rows for list `l`, sort mode `sort` (NM_SORT_*; anything else is NM_SORT_NUMBER) and the favourites of `s` */
void nm_order_build(nm_order_t *o, const nm_list_t *l, int sort, const nm_settings_t *s);
/* the row of list index i, -1 none */
int nm_order_row_of(const nm_order_t *o, int i);

/* favourites (folder names in nm_settings_t.fav) */
int nm_fav_has(const nm_settings_t *s, const char *folder);
/* add (1) or remove (0) `folder`; -1: the list is full (NM_SET_FAV_MAX), nothing changed */
int nm_fav_toggle(nm_settings_t *s, const char *folder);
/* remove `folder` if it is there; 1 removed */
int nm_fav_remove(nm_settings_t *s, const char *folder);

#endif
