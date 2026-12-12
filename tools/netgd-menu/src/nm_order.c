/* The order the list is shown in: nm_order.h.  LOG R278.  Nothing here has run on a Dreamcast. */
#include <stdio.h>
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

/* ---- the disc part of a title (R279) ---- */

static int lc(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

/* "disc N", "disc N of M", "disc N/M" or "cd N" exactly (s .. e, lower-cased compare): 1 and *n, *m */
static int disc_words(const char *s, const char *e, int *n, int *m)
{
    const char *p = s;
    int v = 0, w = 0, nd = 0;
    while (p < e && *p == ' ') p++;
    if (e - p >= 4 && lc(p[0]) == 'd' && lc(p[1]) == 'i' && lc(p[2]) == 's' && lc(p[3]) == 'c') p += 4;
    else if (e - p >= 2 && lc(p[0]) == 'c' && lc(p[1]) == 'd') p += 2;
    else return 0;
    while (p < e && (*p == ' ' || *p == '-')) p++;
    for (; p < e && *p >= '0' && *p <= '9' && nd < 3; p++, nd++) v = v * 10 + (*p - '0');
    if (!nd || v < 1 || v > 20) return 0;
    *n = v; *m = 0;
    while (p < e && *p == ' ') p++;
    if (p == e) return 1;
    if (*p == '/') p++;
    else if (e - p >= 2 && lc(p[0]) == 'o' && lc(p[1]) == 'f') p += 2;
    else return 0;
    while (p < e && *p == ' ') p++;
    for (nd = 0; p < e && *p >= '0' && *p <= '9' && nd < 3; p++, nd++) w = w * 10 + (*p - '0');
    while (p < e && *p == ' ') p++;
    if (!nd || p != e || w < v || w > 20) return 0;
    *m = w;
    return 1;
}

int nm_order_disc(const char *title, char *base, size_t basen, int *disc, int *discs)
{
    const char *e = title + strlen(title), *b = NULL;
    int n = 0, m = 0;
    size_t len;
    while (e > title && e[-1] == ' ') e--;
    if (e > title && (e[-1] == ')' || e[-1] == ']')) {                  /* (Disc N) [Disc N] (Disc N of M) (CD N) */
        char open = e[-1] == ')' ? '(' : '[';
        const char *o = e - 1;
        while (o > title && *o != open) o--;
        if (*o == open && disc_words(o + 1, e - 1, &n, &m)) b = o;
    } else {
        /* "Disc N of M" (after a blank or '-'), "- Disc N", "CD N" (after a blank) */
        for (const char *p = e - 1; p > title && !b; p--) {
            int kind = (e - p >= 4 && lc(p[0]) == 'd' && lc(p[1]) == 'i' && lc(p[2]) == 's' && lc(p[3]) == 'c') ? 1 :
                       (e - p >= 2 && lc(p[0]) == 'c' && lc(p[1]) == 'd') ? 2 : 0;
            const char *q = p;
            if (!kind || (p[-1] != ' ' && p[-1] != '-')) continue;
            if (!disc_words(p, e, &n, &m)) continue;
            while (q > title && q[-1] == ' ') q--;
            if (kind == 1 && !m && !(q > title && q[-1] == '-')) continue;  /* plain "Disc N" needs the '-' */
            b = p;
        }
    }
    if (!b) return 0;
    while (b > title && (b[-1] == ' ' || b[-1] == '-' || b[-1] == ':' || b[-1] == ',')) b--;
    len = (size_t)(b - title);
    if (len < 2) return 0;
    if (len >= basen) len = basen - 1;
    memcpy(base, title, len);
    base[len] = 0;
    *disc = n;
    *discs = m;
    return 1;
}

/* ---- the build ---- */

/* qsort has no context argument: what is being sorted (one build at a time, single thread) */
static const nm_list_t *g_l;
static const char *g_key[NM_MAX_GAMES];         /* candidates: the base, compared case-insensitively */
static uint8_t g_dn[NM_MAX_GAMES], g_dm[NM_MAX_GAMES];
static char g_base[NM_MAX_GAMES][NM_TITLE_MAX + 1];
static const char *g_rt[NM_MAX_GAMES];          /* rows being sorted: their title */

static int by_base(const void *pa, const void *pb)
{
    int a = *(const int16_t *)pa, b = *(const int16_t *)pb, c = ci_cmp(g_key[a], g_key[b]);
    if (c) return c;
    if (g_dn[a] != g_dn[b]) return g_dn[a] - g_dn[b];
    return a - b;
}

/* rows are sorted as list indexes of their first member, with their title in g_rt[first member] */
static int by_name(const void *pa, const void *pb)
{
    int a = *(const int16_t *)pa, b = *(const int16_t *)pb;
    int c = ci_cmp(g_rt[a], g_rt[b]);
    return c ? c : a - b;
}

/* two product numbers that can be one set's: both unknown, or the same length and the same but for the last 2 characters */
static int product_ok(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    if (!la || !lb) return 1;
    return la == lb && la > 2 && !strncmp(a, b, la - 2);
}

static void find_groups(nm_order_t *o, const nm_list_t *l, int16_t *ingrp)
{
    static int16_t cand[NM_MAX_GAMES];
    int k = 0;
    o->ngroups = 0;
    for (int i = 0; i < l->count; i++) {
        const nm_game_t *g = &l->items[i];
        int d = 0, m = 0;
        ingrp[i] = -1;
        if (g->state == NM_ST_EMPTY || g->state == NM_ST_ERROR) continue;
        if (nm_order_disc(g->title, g_base[i], sizeof g_base[i], &d, &m)) {
            if (g->discs && (g->disc != d || (m && g->discs != m))) continue;   /* the IP.BIN says otherwise: not grouped */
            if (!m) m = g->discs;
        } else if (g->discs > 1) {                                       /* the IP.BIN's device information alone */
            snprintf(g_base[i], sizeof g_base[i], "%s", g->title);
            d = g->disc;
            m = g->discs;
        } else continue;
        g_key[i] = g_base[i];
        g_dn[i] = (uint8_t)d;
        g_dm[i] = (uint8_t)m;
        cand[k++] = (int16_t)i;
    }
    g_l = l;
    qsort(cand, (size_t)k, sizeof cand[0], by_base);
    for (int a = 0; a < k;) {
        int b = a + 1, ok = 1;
        while (b < k && !ci_cmp(g_key[cand[a]], g_key[cand[b]])) b++;
        if (b - a < 2 || b - a > NM_GROUP_MAX || o->ngroups >= NM_GROUPS_MAX) ok = 0;
        for (int x = a; ok && x < b; x++) {
            const nm_game_t *gx = &l->items[cand[x]];
            if (x > a && g_dn[cand[x]] == g_dn[cand[x - 1]]) ok = 0;    /* two "disc 1": not one set */
            for (int y = a; ok && y < b; y++) {
                if (g_dm[cand[x]] && g_dm[cand[y]] && g_dm[cand[x]] != g_dm[cand[y]]) ok = 0;
                if (g_dm[cand[y]] && g_dn[cand[x]] > g_dm[cand[y]]) ok = 0;
                if (!product_ok(gx->product, l->items[cand[y]].product)) ok = 0;
            }
        }
        if (ok) {
            nm_group_t *G = &o->grp[o->ngroups];
            G->n = (uint8_t)(b - a);
            for (int x = a; x < b; x++) {
                G->mem[x - a] = cand[x];
                G->disc[x - a] = g_dn[cand[x]];
                ingrp[cand[x]] = (int16_t)o->ngroups;
            }
            snprintf(G->base, sizeof G->base, "%s", g_base[cand[a]]);
            o->ngroups++;
        }
        a = b;
    }
    g_l = NULL;
}

void nm_order_build(nm_order_t *o, const nm_list_t *l, int sort, const nm_settings_t *s)
{
    nm_order_build2(o, l, sort, s, 1);
}

void nm_order_build2(nm_order_t *o, const nm_list_t *l, int sort, const nm_settings_t *s, int group)
{
    static uint8_t isfav[NM_MAX_GAMES], seen[NM_GROUPS_MAX];
    static int16_t ingrp[NM_MAX_GAMES], first[NM_MAX_GAMES];
    static char gt[NM_GROUPS_MAX][NM_TITLE_MAX + 1];
    int n = 0;
    o->gen++;
    for (int i = 0; i < l->count; i++) {
        o->row[i] = -1;
        isfav[i] = s->nfav ? (uint8_t)nm_fav_has(s, l->items[i].folder) : 0;      /* once per item: nfav x count compares */
    }
    if (group) find_groups(o, l, ingrp);
    else {
        o->ngroups = 0;
        for (int i = 0; i < l->count; i++) ingrp[i] = -1;
    }
    /* a group is pinned when any member is a favourite */
    for (int g = 0; g < o->ngroups; g++) {
        int f = 0;
        for (int k = 0; k < o->grp[g].n; k++) f |= isfav[o->grp[g].mem[k]];
        for (int k = 0; k < o->grp[g].n; k++) isfav[o->grp[g].mem[k]] = (uint8_t)f;
        snprintf(gt[g], sizeof gt[g], "%s", o->grp[g].base);
        seen[g] = 0;
    }
    /* the rows: each single game, and each group once at its first member in the list order (first[] = that index) */
    for (int i = 0; i < l->count; i++) {
        int g = ingrp[i];
        if (g >= 0) { if (seen[g]) continue; seen[g] = 1; }
        first[n++] = (int16_t)i;
        g_rt[i] = g >= 0 ? gt[g] : l->items[i].title;
    }
    o->count = n;
    /* favourites first, then the rest, each in the list's order */
    {
        static int16_t tmp[NM_MAX_GAMES];
        int m = 0;
        for (int pass = 0; pass < 2; pass++)
            for (int r = 0; r < n; r++)
                if (isfav[first[r]] == !pass) tmp[m++] = first[r];
        memcpy(first, tmp, (size_t)n * sizeof first[0]);
    }
    o->pinned = 0;
    while (o->pinned < n && isfav[first[o->pinned]]) o->pinned++;
    if (sort == NM_SORT_NAME) {
        qsort(first, (size_t)o->pinned, sizeof first[0], by_name);
        qsort(first + o->pinned, (size_t)(n - o->pinned), sizeof first[0], by_name);
    }
    for (int r = 0; r < n; r++) {
        int g = ingrp[first[r]];
        o->group[r] = (int16_t)g;
        o->item[r] = g >= 0 ? o->grp[g].mem[0] : first[r];         /* a group's row stands for its lowest disc */
        o->fav[r] = r < o->pinned;
        if (g >= 0) for (int k = 0; k < o->grp[g].n; k++) o->row[o->grp[g].mem[k]] = (int16_t)r;
        else o->row[first[r]] = (int16_t)r;
    }
}

int nm_order_row_of(const nm_order_t *o, int i)
{
    return i >= 0 && i < NM_MAX_GAMES ? o->row[i] : -1;
}

void nm_order_row_title(const nm_order_t *o, const nm_list_t *l, int row, char *out, size_t n)
{
    if (row < 0 || row >= o->count) { if (n) out[0] = 0; return; }
    if (o->group[row] >= 0) {
        const nm_group_t *G = &o->grp[o->group[row]];
        snprintf(out, n, "%s (%u discs)", G->base, (unsigned)G->n);
    } else snprintf(out, n, "%s", l->items[o->item[row]].title);
}
