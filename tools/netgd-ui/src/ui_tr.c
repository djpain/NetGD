#include <string.h>
#include <stdio.h>
#include "ui_tr.h"

#define CAP_MAX 4

typedef struct { const char *p; size_t n; } cap_t;

/* match the pattern p against all of s; '*' = one or more characters, shortest first */
static int glob(const char *p, const char *s, cap_t *caps, int nc)
{
    if (!*p) return !*s;
    if (*p == '*') {
        if (nc >= CAP_MAX) return 0;
        for (size_t k = 1; s[k - 1]; k++) {
            caps[nc].p = s;
            caps[nc].n = k;
            if (glob(p + 1, s + k, caps, nc + 1)) return 1;
        }
        return 0;
    }
    if (*p != *s) return 0;
    return glob(p + 1, s + 1, caps, nc);
}

static int stars(const char *p)
{
    int n = 0;
    for (; *p; p++) n += *p == '*';
    return n;
}

int ui_lang = UI_LANG_JA;

const char *ui_l(const char *ja, const char *en)
{
    return ui_lang == UI_LANG_EN ? en : ja;
}

int ui_tr_one(const ui_tr_t *tab, size_t n, const char *in, char *out, size_t on)
{
    if (ui_lang == UI_LANG_EN) { snprintf(out, on, "%s", in); return 0; }
    /* two passes: the texts without '*' first, so that "Starting network ..." is not taken by "Starting * ..." */
    for (int pass = 0; pass < 2; pass++)
        for (size_t i = 0; i < n; i++) {
            cap_t caps[CAP_MAX];
            size_t o = 0;
            int k = 0, st = stars(tab[i].en);
            if ((st != 0) != (pass != 0) || st > CAP_MAX || !glob(tab[i].en, in, caps, 0)) continue;
            for (const char *j = tab[i].ja; *j && o + 1 < on; j++) {
                if (*j == '*' && k < st) {
                    for (size_t m = 0; m < caps[k].n && o + 1 < on; m++) out[o++] = caps[k].p[m];
                    k++;
                } else out[o++] = *j;
            }
            if (on) out[o] = 0;
            return 1;
        }
    snprintf(out, on, "%s", in);
    return 0;
}

void ui_trim(const char *in, char *out, size_t on)
{
    size_t n;
    while (*in == ' ') in++;
    n = strlen(in);
    while (n && in[n - 1] == ' ') n--;
    if (n >= on) n = on ? on - 1 : 0;
    if (on) { memmove(out, in, n); out[n] = 0; }
}

int ui_tr_line(const ui_tr_t *tab, size_t n, const char *in, char *out, size_t on)
{
    size_t o = 0;
    int known = 0;
    if (!on) return 0;
    out[0] = 0;
    while (*in == ' ') in++;
    while (*in) {
        char piece[256], tr[256];
        const char *e = strstr(in, "  ");
        size_t len = e ? (size_t)(e - in) : strlen(in);
        if (len >= sizeof piece) len = sizeof piece - 1;
        memcpy(piece, in, len);
        piece[len] = 0;
        known += ui_tr_one(tab, n, piece, tr, sizeof tr);
        if (o && o + 2 < on) { out[o++] = ' '; out[o++] = ' '; }
        for (const char *t = tr; *t && o + 1 < on; t++) out[o++] = *t;
        out[o] = 0;
        in += len;
        while (*in == ' ') in++;
    }
    return known;
}

void ui_tr_replace(const ui_tr_t *tab, size_t n, const char *in, char *out, size_t on)
{
    size_t o = 0;
    if (!on) return;
    if (ui_lang == UI_LANG_EN) { snprintf(out, on, "%s", in); return; }
    while (*in && o + 1 < on) {
        size_t i;
        for (i = 0; i < n; i++) {
            size_t l = strlen(tab[i].en);
            if (l && !strncmp(in, tab[i].en, l)) {
                for (const char *j = tab[i].ja; *j && o + 1 < on; j++) out[o++] = *j;
                in += l;
                break;
            }
        }
        if (i == n) out[o++] = *in++;
    }
    out[o] = 0;
}
