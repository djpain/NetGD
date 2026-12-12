/* netgd-ui: the Japanese for fixed English texts of the screens (or none of it: ui_lang).  The programs' cores keep making their English text grids
   and rows (the host tests read those); the view builders show the Japanese of the texts a table knows and the English
   of everything else (file names, firmware strings, messages with values the table has no pattern for), so nothing the
   core says is ever dropped.
   A pattern is the English text with '*' for a part that varies (one or more characters, matched as short as possible);
   its Japanese has the same number of '*', filled with the matched parts in the same order.  Portable C. */
#ifndef NETGD_UI_TR_H
#define NETGD_UI_TR_H
#include <stddef.h>

typedef struct {
    const char *en, *ja;
} ui_tr_t;

/* The language of the screens: UI_LANG_JA (the tables below apply) or UI_LANG_EN (every ui_tr_* gives its input back: the
   cores' English, unchanged).  Set by the program before it builds a view (netgd-menu: the Information screen's choice or
   the console's language; netgd-mgr: the console's language).  Default UI_LANG_JA. */
#define UI_LANG_JA 0
#define UI_LANG_EN 1
extern int ui_lang;
/* the fixed text of a view in the current language */
const char *ui_l(const char *ja, const char *en);
#define UI_L(ja, en) ui_l((ja), (en))

/* 1 when one pattern of tab matches all of `in` (the entries without '*' are tried first, then the patterns, each in table
   order): out = its Japanese with the parts filled in; 0: out = in */
int ui_tr_one(const ui_tr_t *tab, size_t n, const char *in, char *out, size_t on);
/* the line cut at runs of two or more blanks (the grids line their columns up with them), each piece through
   ui_tr_one, joined again with two blanks; leading and trailing blanks go.  Returns how many pieces a pattern knew. */
int ui_tr_line(const ui_tr_t *tab, size_t n, const char *in, char *out, size_t on);
/* `in` with every occurrence of each pair's English replaced by its Japanese (no '*' here) */
void ui_tr_replace(const ui_tr_t *tab, size_t n, const char *in, char *out, size_t on);
/* copy of `in` without leading and trailing blanks */
void ui_trim(const char *in, char *out, size_t on);

#endif
