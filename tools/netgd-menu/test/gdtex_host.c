/* nm_gdtex / nm_pvr on files held in memory (no card image), for test/run_tests.py TestDiscArtCore:
     menu_host gdtex <dir> [--units N] [--ppm OUT]   one run on the files of <dir> (the game folder):
                                                   "GT r=<NM_GT_*> steps=<n> crc=<8 hex> maxsec=<n> opens=<n>"
     menu_host gtfuzz <dir> <seed> <iters>           the files of <dir> mutated (bytes, words, truncations) <iters> times:
                                                   every run must end (step limit) with the reads inside the files
     menu_host pvrfuzz <seed> <iters>                nm_pvr_head / nm_pvr_feed on random headers and data, random chunks
   The memory io models the card's costs roughly: a forward seek costs 1 unit per 1 MiB walked (from 0 when going back),
   a read its 512-byte sectors.  crc is that of the picture as menu_host's ART line (RGB565 little endian, 128 x 128).
   Nothing here runs on a Dreamcast. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include "nm_gdtex.h"
#include "nm_pvr.h"
#include "crc32.h"

#define MAXF 32

typedef struct { char name[NM_GT_NAME]; uint8_t *data; uint32_t size; } mfile_t;

static mfile_t files[MAXF], orig[MAXF];
static int nfiles;
static int cur = -1;
static uint32_t pos, walk;
static long step_sec, max_sec, opens;
static int last_phase;            /* the phase the run was in when it ended (nm_gdtex.c P_*) */
static int io_bad;

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) if (lower((unsigned char)*a) != lower((unsigned char)*b)) return 0;
    return *a == *b;
}

static int has_ext(const char *n, const char *e)
{
    const char *d = strrchr(n, '.');
    return d && ieq(d + 1, e);
}

static int m_image(void *c, char *name, size_t n)
{
    int best = NM_GT_IMG_NONE;
    (void)c;
    for (int i = 0; i < nfiles; i++) {
        int k = has_ext(files[i].name, "gdi") ? NM_GT_IMG_GDI : has_ext(files[i].name, "cdi") ? NM_GT_IMG_CDI :
                has_ext(files[i].name, "cue") ? NM_GT_IMG_CUE : NM_GT_IMG_NONE;
        if (k && (!best || k < best)) { best = k; snprintf(name, n, "%s", files[i].name); }
    }
    return best;
}

static int m_open(void *c, const char *name, uint32_t *size)
{
    (void)c;
    cur = -1;
    opens++;
    for (int i = 0; i < nfiles; i++)
        if (ieq(files[i].name, name)) { cur = i; pos = walk = 0; *size = files[i].size; return 0; }
    return -1;
}

static int m_seek(void *c, uint32_t off, int *units)
{
    (void)c;
    if (cur < 0) { io_bad = 1; return -2; }
    if (off > files[cur].size) { printf("seek past the end: %u > %u\n", (unsigned)off, (unsigned)files[cur].size); io_bad = 1; return -2; }
    if (off == pos) return 1;
    if (*units <= 0) return 0;
    if (off < walk) walk = 0;                           /* FatFs goes back to the chain's start */
    while (off - walk > (1u << 20)) {
        walk += 1u << 20;
        (*units)--;
        if (*units <= 0) { pos = walk; return 0; }
    }
    walk = off & ~((1u << 20) - 1);
    pos = off;
    return 1;
}

static int m_read(void *c, void *buf, uint32_t n, int *units)
{
    (void)c;
    if (cur < 0 || (uint64_t)pos + n > files[cur].size) {
        printf("read outside the file: %u+%u > %u\n", (unsigned)pos, (unsigned)n, cur < 0 ? 0u : (unsigned)files[cur].size);
        io_bad = 1;
        return -2;
    }
    memcpy(buf, files[cur].data + pos, n);
    step_sec += (long)(n ? (pos + n - 1) / 512 - pos / 512 + 1 : 0);
    *units -= (int)(n ? (pos + n - 1) / 512 - pos / 512 + 1 : 0);
    pos += n;
    return 0;
}

static void m_close(void *c) { (void)c; cur = -1; }

static const nm_gt_io_t mio = { NULL, m_image, m_open, m_seek, m_read, m_close };

static int load_dir(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    if (!d) return -1;
    nfiles = 0;
    while ((e = readdir(d)) && nfiles < MAXF) {
        char path[1024];
        FILE *f;
        long sz;
        if (e->d_name[0] == '.') continue;
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (!(f = fopen(path, "rb"))) continue;
        fseek(f, 0, SEEK_END);
        sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (sz < 0) { fclose(f); continue; }
        orig[nfiles].data = malloc((size_t)sz + 1);
        orig[nfiles].size = (uint32_t)sz;
        if (sz && fread(orig[nfiles].data, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); continue; }
        fclose(f);
        snprintf(orig[nfiles].name, sizeof orig[nfiles].name, "%s", e->d_name);
        files[nfiles] = orig[nfiles];
        nfiles++;
    }
    closedir(d);
    /* a fixed order (readdir's is the host's): by name */
    for (int i = 0; i < nfiles; i++)
        for (int j = i + 1; j < nfiles; j++)
            if (strcmp(orig[j].name, orig[i].name) < 0) { mfile_t t = orig[i]; orig[i] = orig[j]; orig[j] = t; }
    for (int i = 0; i < nfiles; i++) files[i] = orig[i];
    return nfiles;
}

static uint16_t out[NM_PVR_OUT * NM_PVR_OUT];

static uint32_t out_crc(void)
{
    static uint8_t le[sizeof out];
    for (int i = 0; i < NM_PVR_OUT * NM_PVR_OUT; i++) { le[2 * i] = (uint8_t)out[i]; le[2 * i + 1] = (uint8_t)(out[i] >> 8); }
    return ng_crc32(0, le, sizeof le);
}

/* run to the end: the result; *steps */
static int run(int units, long limit, long *steps)
{
    static nm_gt_t g;
    int r = NM_GT_MORE;
    nm_gt_begin(&g, &mio);
    cur = -1;
    max_sec = opens = 0;
    last_phase = 0;
    io_bad = 0;
    for (*steps = 0; *steps < limit; (*steps)++) {
        step_sec = 0;
        r = nm_gt_step(&g, units, out);
        if (step_sec > max_sec) max_sec = step_sec;
        if (r != NM_GT_MORE) break;
        last_phase = g.phase;
    }
    if (cur >= 0) { printf("file left open after the end\n"); io_bad = 1; }
    return r;
}

int gdtex_cmd(int argc, char **argv)
{
    int units = NM_GT_UNITS, r;
    const char *ppm = NULL;
    long steps;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--units") && i + 1 < argc) units = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ppm") && i + 1 < argc) ppm = argv[++i];
    }
    if (load_dir(argv[2]) < 0) { printf("cannot read %s\n", argv[2]); return 2; }
    memset(out, 0, sizeof out);
    r = run(units, 1000000, &steps);
    printf("GT r=%d steps=%ld crc=%08X maxsec=%ld opens=%ld bad=%d phase=%d\n", r, steps, (unsigned)out_crc(), max_sec, opens,
           io_bad, last_phase);
    if (ppm && r == NM_GT_DONE) {
        FILE *f = fopen(ppm, "wb");
        if (f) {
            fprintf(f, "P6\n128 128\n255\n");
            for (int i = 0; i < 128 * 128; i++) {
                uint16_t v = out[i];
                fputc((v >> 11) << 3, f); fputc(((v >> 5) & 63) << 2, f); fputc((v & 31) << 3, f);
            }
            fclose(f);
        }
    }
    return io_bad ? 3 : 0;
}

static uint32_t rng;
static uint32_t rnd(void) { rng = rng * 1103515245u + 12345u; return rng >> 8; }

int gtfuzz_cmd(int argc, char **argv)
{
    static uint8_t *work[MAXF];
    long counts[5] = { 0, 0, 0, 0, 0 }, steps, worst = 0;
    int iters;
    if (argc < 5 || load_dir(argv[2]) <= 0) { printf("usage: gtfuzz <dir> <seed> <iters>\n"); return 2; }
    rng = (uint32_t)strtoul(argv[3], NULL, 0);
    iters = atoi(argv[4]);
    for (int i = 0; i < nfiles; i++) work[i] = malloc(orig[i].size + 1);
    for (int it = 0; it < iters; it++) {
        int nm = 1 + (int)(rnd() % 8), r;
        for (int i = 0; i < nfiles; i++) {
            memcpy(work[i], orig[i].data, orig[i].size);
            files[i] = orig[i];
            files[i].data = work[i];
        }
        for (int m = 0; m < nm; m++) {
            mfile_t *f = &files[rnd() % (uint32_t)nfiles];
            uint32_t at, kind = rnd() % 10;
            if (!f->size) continue;
            /* where: anywhere, the first or last 8 KiB (headers, descriptors), or near a marker of the formats */
            switch (rnd() % 4) {
            case 0: at = rnd() % f->size; break;
            case 1: at = rnd() % (f->size < 8192 ? f->size : 8192); break;
            case 2: at = f->size - 1 - rnd() % (f->size < 8192 ? f->size : 8192); break;
            default: {
                static const char *marks[] = { "CD001", "PVRT", "GBIX", "0GDTEX", "TRACK", "FILE", "INDEX", "\x01\x00\x00\x00\xFF" };
                const char *mk = marks[rnd() % 8];
                size_t ml = strlen(mk);
                uint32_t start = rnd() % f->size;
                at = start;
                for (uint32_t k = 0; k + ml <= f->size; k++) {
                    uint32_t p = (start + k) % (f->size - (uint32_t)ml + 1);
                    if (!memcmp(f->data + p, mk, ml)) { at = p + rnd() % 24; break; }
                }
                if (at >= f->size) at = f->size - 1;
            }
            }
            if (kind < 5) f->data[at] ^= (uint8_t)(1u << (rnd() % 8));
            else if (kind < 7) f->data[at] = (uint8_t)rnd();
            else if (kind < 9) {                        /* a 32-bit word: 0, all ones, big, random */
                static const uint32_t vals[] = { 0, 0xFFFFFFFFu, 0x7FFFFFFFu, 0x80000000u, 0x00010000u };
                uint32_t v = (rnd() & 1) ? vals[rnd() % 5] : rnd() << 8 ^ rnd();
                for (int b = 0; b < 4 && at + (uint32_t)b < f->size; b++) f->data[at + b] = (uint8_t)(v >> (8 * b));
            } else f->size = at;                        /* truncated */
        }
        r = run(NM_GT_UNITS, 200000, &steps);
        if (steps >= 200000) { printf("FUZZ HANG iter %d\n", it); return 4; }
        if (io_bad) { printf("FUZZ BAD IO iter %d\n", it); return 3; }
        if (max_sec > worst) worst = max_sec;
        counts[r + 2]++;
    }
    printf("FUZZ OK iters=%d card=%ld nopic=%ld more=%ld done=%ld maxsec=%ld\n", iters, counts[0], counts[1], counts[2], counts[3],
           worst);
    return 0;
}

int pvrfuzz_cmd(int argc, char **argv)
{
    static uint8_t file[700 * 1024];
    static nm_pvr_t d;
    static const int dfs[] = { 1, 2, 3, 4, 9, 11, 5, 13, 0x12, 0 };
    long ok = 0, done = 0;
    int iters;
    if (argc < 4) return 2;
    rng = (uint32_t)strtoul(argv[2], NULL, 0);
    iters = atoi(argv[3]);
    for (int it = 0; it < iters; it++) {
        uint32_t fsize = 16 + rnd() % (sizeof file - 16), p = 0, w, h, off;
        for (uint32_t i = 0; i < fsize; i++) file[i] = (uint8_t)rnd();
        if (rnd() & 1) {
            uint32_t gl = (rnd() & 3) ? 8 : rnd() % 1200;
            memcpy(file, "GBIX", 4);
            file[4] = (uint8_t)gl; file[5] = (uint8_t)(gl >> 8); file[6] = file[7] = 0;
            p = 8 + gl;
        }
        if (p + 16 <= fsize) {
            memcpy(file + p, "PVRT", 4);
            file[p + 8] = (uint8_t)(rnd() % 4);
            file[p + 9] = (uint8_t)dfs[rnd() % 10];
            w = (rnd() & 1) ? 1u << (rnd() % 11) : rnd() % 1100;
            h = (rnd() & 1) ? w : (rnd() & 1) ? 1u << (rnd() % 11) : rnd() % 1100;
            file[p + 12] = (uint8_t)w; file[p + 13] = (uint8_t)(w >> 8);
            file[p + 14] = (uint8_t)h; file[p + 15] = (uint8_t)(h >> 8);
        }
        if (nm_pvr_head(&d, file, fsize < 2048 ? fsize : 2048, fsize, out) != 0) continue;
        ok++;
        if (d.lo >= d.hi || d.hi > fsize) { printf("PVRFUZZ bad range\n"); return 3; }
        off = (rnd() & 1) ? 0 : d.lo - (d.lo > 100 ? rnd() % 100 : 0);
        while (off < fsize) {
            uint32_t n = 1 + rnd() % 3000, back;
            int r;
            if (off + n > fsize) n = fsize - off;
            r = nm_pvr_feed(&d, off, file + off, n, out);
            if (r < 0) { printf("PVRFUZZ gap\n"); return 3; }
            if (r == 1) { done++; break; }
            back = rnd() % 4 == 0 ? rnd() % (n + 1) : 0;    /* overlap the next chunk now and then */
            off += n - back;
        }
    }
    printf("PVRFUZZ OK iters=%d decoded=%ld done=%ld\n", iters, ok, done);
    return 0;
}
