/* The order the list is shown in: nm_order.h.  LOG R278.  Nothing here has run on a Dreamcast. */
#include <stdlib.h>
#include <string.h>
#include "nm_order.h"

int nm_fav_has(const nm_settings_t *s, const char *folder)
{
    for (int i = 0; i < s->nfav; i++)
        if (!strcmp(s->fav[i], folder)) return 1;
    return 0;
}

int nm_fav_remove(nm_settings_t *s, const char *folder)
{
    for (int i = 0; i < s->nfav; i++) {
        if (strcmp(s->fav[i], folder)) continue;
        memmove(s->fav[i], s->fav[i + 1], (size_t)(s->nfav - i - 1) * sizeof s->fav[0]);
        s->nfav--;
        return 1;
    }
    return 0;
}

int nm_fav_toggle(nm_settings_t *s, const char *folder)
{
    if (nm_fav_remove(s, folder)) return 0;
    if (s->nfav >= NM_SET_FAV_MAX || strlen(folder) > NM_FOLDER_MAX) return -1;
    memcpy(s->fav[s->nfav], folder, strlen(folder) + 1);
    s->nfav++;
    return 1;
}

static int ci_cmp(const char *a, const char *b)
{
    for (;; a++, b++) {
        int x = (unsigned char)*a, y = (unsigned char)*b;
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y || !x) return x - y;
    }
}

/* qsort has no context argument: the list being sorted (one build at a time, single thread) */
static const nm_list_t *g_l;

static int by_name(const void *pa, const void *pb)
{
    int a = *(const int16_t *)pa, b = *(const int16_t *)pb;
    int c = ci_cmp(g_l->items[a].title, g_l->items[b].title);
    return c ? c : a - b;
}

void nm_order_build(nm_order_t *o, const nm_list_t *l, int sort, const nm_settings_t *s)
{
    static uint8_t isfav[NM_MAX_GAMES];
    int n = 0;
    o->count = l->count;
    o->gen++;
    for (int i = 0; i < l->count; i++) {
        o->row[i] = -1;
        isfav[i] = s->nfav ? (uint8_t)nm_fav_has(s, l->items[i].folder) : 0;      /* once per item: nfav x count compares */
    }
    /* favourites first, then the rest, each in the list's order */
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < l->count; i++)
            if (isfav[i] == !pass) o->item[n++] = (int16_t)i;
    o->pinned = 0;
    while (o->pinned < n && isfav[o->item[o->pinned]]) o->pinned++;
    if (sort == NM_SORT_NAME) {
        g_l = l;
        qsort(o->item, (size_t)o->pinned, sizeof o->item[0], by_name);
        qsort(o->item + o->pinned, (size_t)(n - o->pinned), sizeof o->item[0], by_name);
        g_l = NULL;
    }
    for (int r = 0; r < n; r++) {
        o->row[o->item[r]] = (int16_t)r;
        o->fav[r] = r < o->pinned;
    }
}

int nm_order_row_of(const nm_order_t *o, int i)
{
    return i >= 0 && i < o->count ? o->row[i] : -1;
}
