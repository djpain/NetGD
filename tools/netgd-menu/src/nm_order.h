/* The order the list is SHOWN in (DC TOOLBOX plan stage 2, LOG R278).

   nm_list_t.items stays in the scan's order (numbered folders by number, then named folders by name: nm_scan walks it by
   index and its removals shift it).  The rows on the screen are a separate array built from it:
     - favourites first (pinned on top), then the rest;
     - inside each part: NM_SORT_NUMBER = the list's own order, NM_SORT_NAME = the title (ASCII, case-insensitive), the
       list's order between equal titles.
   R279: the discs of one multi-disc game are ONE row (a group, nm_order_disc below), placed where its first member is in
   the list order (NM_SORT_NUMBER) or by its base title (NM_SORT_NAME); a favourite on any member pins the group.
   It is rebuilt whenever something it depends on changes (a scan step: titles, states, removals; a favourite; the sort
   mode).  The UI keeps its cursor on the same folder across a rebuild (cursor_folder).  Portable C, no I/O. */
#ifndef NM_ORDER_H
#define NM_ORDER_H
#include <stdint.h>
#include "nm.h"
#include "nm_list.h"
#include "nm_store.h"

#define NM_GROUP_MAX  8                 /* discs in one group (more: not grouped) */
#define NM_GROUPS_MAX 256               /* groups on a card (more: the rest stay single rows) */

typedef struct {
    uint8_t n;                          /* members, 2 .. NM_GROUP_MAX, by disc number */
    int16_t mem[NM_GROUP_MAX];          /* list indexes */
    uint8_t disc[NM_GROUP_MAX];         /* their disc numbers */
    char base[NM_TITLE_MAX + 1];        /* the title without the disc part */
} nm_group_t;

typedef struct {
    int count;                          /* rows */
    uint32_t gen;                       /* +1 at every build (the view rebuilds) */
    int pinned;                         /* the first `pinned` rows are favourites */
    int16_t item[NM_MAX_GAMES];         /* row -> list index */
    int16_t row[NM_MAX_GAMES];          /* list index -> row (-1: not shown) */
    uint8_t fav[NM_MAX_GAMES];          /* row -> 1 when it is a favourite */
    int16_t group[NM_MAX_GAMES];        /* row -> group index, -1 a single game (item[] is then the group's disc 1) */
    int ngroups;
    nm_group_t grp[NM_GROUPS_MAX];
} nm_order_t;

/* R279: a title's disc part.  1 = found: *disc (1..20), *discs (0 = not said), base = the title without it.  Recognised at
   the END of the title only: "(Disc N)", "[Disc N]", "(Disc N of M)", "(Disc N/M)", "Disc N of M", "- Disc N", "(CD N)",
   "CD N" (case-insensitive; N, M decimal).  The base must keep at least 2 characters. */
int nm_order_disc(const char *title, char *base, size_t basen, int *disc, int *discs);
/* the text a row shows: a group's base title and its disc count ("Shenmue (3 discs)"), else the game's title */
void nm_order_row_title(const nm_order_t *o, const nm_list_t *l, int row, char *out, size_t n);

/* the rows for list `l`, sort mode `sort` (NM_SORT_*; anything else is NM_SORT_NUMBER) and the favourites of `s` */
void nm_order_build(nm_order_t *o, const nm_list_t *l, int sort, const nm_settings_t *s);
/* the same with grouping switched off (group = 0): every game its own row */
void nm_order_build2(nm_order_t *o, const nm_list_t *l, int sort, const nm_settings_t *s, int group);
/* the row of list index i, -1 none */
int nm_order_row_of(const nm_order_t *o, int i);

/* favourites (folder names in nm_settings_t.fav) */
int nm_fav_has(const nm_settings_t *s, const char *folder);
/* add (1) or remove (0) `folder`; -1: the list is full (NM_SET_FAV_MAX), nothing changed */
int nm_fav_toggle(nm_settings_t *s, const char *folder);
/* remove `folder` if it is there; 1 removed */
int nm_fav_remove(nm_settings_t *s, const char *folder);

#endif
