/* Host build: eight VMUs in RAM (plugged in / out through /api/test/vmu), with the vmuapi.h hooks. */
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include "mgr_vmuplat.h"
#include "vmuapi.h"
#include "vmucore.h"
#include "host.h"
#include "mgr_plat.h"

static struct { int present, bad; uint8_t img[VMU_IMAGE_SIZE]; uint32_t crc; } v[8];
static int reported[8];
static pthread_mutex_t core;
static int inited;

void vmuplat_init(void)
{
    pthread_mutexattr_t a;
    if (inited) return;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&core, &a);
    inited = 1;
}

void vmuapi_core_lock(void) { vmuplat_init(); pthread_mutex_lock(&core); }
void vmuapi_core_unlock(void) { pthread_mutex_unlock(&core); }

void vmuapi_timestamp(uint8_t ts[8]) { vc_encode_timestamp(ts, 2026, 12, 4, 12, 0, 0, 4); }

int host_vmu_insert(int s, int format)
{
    uint8_t ts[8];
    if (s < 0 || s > 7) return -1;
    vmuapi_core_lock();
    memset(v[s].img, 0, sizeof v[s].img);
    vmuapi_timestamp(ts);
    if (format) vc_format(v[s].img, ts);
    v[s].crc = vc_crc32(v[s].img, VMU_IMAGE_SIZE);
    v[s].present = 1;
    v[s].bad = 0;
    vmuapi_core_unlock();
    return 0;
}

/* a VMU that is plugged in but cannot be read (dead, or not a VMU at all) */
void host_vmu_insert_bad(int s)
{
    if (s < 0 || s > 7) return;
    v[s].present = 1;
    v[s].bad = 1;
}

int vmuplat_unreadable(int s) { return v[s].present && v[s].bad; }

void host_vmu_remove(int s)
{
    if (s >= 0 && s < 8) v[s].present = 0;
}

int vmuapi_slot(int s, vmuapi_slot_t *info, uint8_t *img)
{
    vmuapi_core_lock();
    info->present = v[s].present;
    info->readable = v[s].present && !v[s].bad;
    info->crc = v[s].crc;
    if (img && info->readable) memcpy(img, v[s].img, VMU_IMAGE_SIZE);
    vmuapi_core_unlock();
    return v[s].present && v[s].bad ? -101 : 0;         /* savemgr's ST_ERR_READ */
}

/* the tests make a commit last this long (a real VMU write takes seconds): "back" must not cut one */
volatile int host_vmu_commit_delay_ms;

int vmuplat_commit(int s, const uint8_t *img, uint32_t base_crc, int *blocks, uint32_t *new_crc, const char **err)
{
    return vmuplat_commit_progress(s, img, base_crc, blocks, new_crc, err, NULL, NULL, 0);
}

/* the tests' faults (/api/test/vmul): the k-th block a commit writes (0-based, in the store's order) fails, or the VMU is
   pulled out just before it; -1 = never.  Each fires once. */
volatile int host_vmu_fail_block = -1, host_vmu_pull_block = -1;
volatile int host_vmu_reads, host_vmu_fresh_commits;            /* vmuplat_read calls (the tests count the re-reads) */

int vmuplat_read(int s, uint8_t *img, uint32_t *crc, vmuplat_progress_t cb, void *ctx)
{
    host_vmu_reads++;
    vmuapi_core_lock();
    if (!v[s].present) { vmuapi_core_unlock(); return 404; }
    if (v[s].bad) { vmuapi_core_unlock(); return 503; }
    memcpy(img, v[s].img, VMU_IMAGE_SIZE);
    *crc = v[s].crc;
    vmuapi_core_unlock();
    if (cb) cb(VMU_BLOCK_COUNT, VMU_BLOCK_COUNT, ctx);
    return 200;
}

/* savemgr store.c's order: the user area, the FAT (254), the directory (253 down to 241), the root (255) */
static int order_blocks(const uint8_t *a, const uint8_t *b, uint8_t *out)
{
    int n = 0;
#define DIFF(k) (memcmp(a + (k) * VMU_BLOCK_SIZE, b + (k) * VMU_BLOCK_SIZE, VMU_BLOCK_SIZE) != 0)
    for (int k = 0; k < 241; k++) if (DIFF(k)) out[n++] = (uint8_t)k;
    if (DIFF(254)) out[n++] = 254;
    for (int k = 253; k >= 241; k--) if (DIFF(k)) out[n++] = (uint8_t)k;
    if (DIFF(255)) out[n++] = 255;
#undef DIFF
    return n;
}

int vmuplat_commit_progress(int s, const uint8_t *img, uint32_t base_crc, int *blocks, uint32_t *new_crc, const char **err,
                            vmuplat_progress_t cb, void *ctx, int fresh)
{
    uint8_t order[VMU_BLOCK_COUNT];
    if (fresh) host_vmu_fresh_commits++;        /* the images here are the VMUs themselves: always "fresh" */
    int n;
    if (host_vmu_commit_delay_ms > 0) mgr_sleep_ms((uint32_t)host_vmu_commit_delay_ms);
    vmuapi_core_lock();
    *blocks = 0;
    *new_crc = v[s].crc;
    if (!v[s].present) { vmuapi_core_unlock(); *err = "no VMU"; return 404; }
    if (v[s].bad) { vmuapi_core_unlock(); *err = "cannot read the VMU"; return 503; }
    if (v[s].crc != base_crc) { vmuapi_core_unlock(); *err = "the VMU changed before writing"; return 412; }
    n = order_blocks(v[s].img, img, order);
    for (int i = 0; i < n; i++) {
        int b = order[i];
        if (i == host_vmu_pull_block || i == host_vmu_fail_block) {
            if (i == host_vmu_pull_block) { v[s].present = 0; host_vmu_pull_block = -1; }
            else host_vmu_fail_block = -1;
            v[s].crc = vc_crc32(v[s].img, VMU_IMAGE_SIZE);      /* what was written so far stays */
            *new_crc = v[s].crc;
            vmuapi_core_unlock();
            *err = "write / verify failed";
            return 500;
        }
        memcpy(v[s].img + b * VMU_BLOCK_SIZE, img + b * VMU_BLOCK_SIZE, VMU_BLOCK_SIZE);
        if (cb) cb(i + 1, n, ctx);
    }
    v[s].crc = vc_crc32(v[s].img, VMU_IMAGE_SIZE);
    *blocks = n;
    *new_crc = v[s].crc;
    *err = NULL;
    vmuapi_core_unlock();
    return 200;
}

/* /api/test/vmul: a VMU's image as the tests give or want it */
int host_vmu_get(int s, uint8_t *img)
{
    if (s < 0 || s > 7 || !v[s].present) return -1;
    vmuapi_core_lock();
    memcpy(img, v[s].img, VMU_IMAGE_SIZE);
    vmuapi_core_unlock();
    return 0;
}

int host_vmu_set(int s, const uint8_t *img)
{
    if (s < 0 || s > 7) return -1;
    vmuapi_core_lock();
    memcpy(v[s].img, img, VMU_IMAGE_SIZE);
    v[s].crc = vc_crc32(v[s].img, VMU_IMAGE_SIZE);
    v[s].present = 1;
    v[s].bad = 0;
    vmuapi_core_unlock();
    return 0;
}

uint32_t vmuplat_poll(void)
{
    uint32_t ch = 0;
    for (int s = 0; s < 8; s++)
        if (v[s].present + v[s].bad != reported[s]) { reported[s] = v[s].present + v[s].bad; ch |= 1u << s; }
    return ch;
}

void vmuplat_state(int s, int *present, int *have_crc, uint32_t *crc)
{
    *present = v[s].present;
    *have_crc = v[s].present && !v[s].bad;
    *crc = v[s].crc;
}
