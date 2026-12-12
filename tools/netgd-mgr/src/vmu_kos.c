/* KOS: the VMUs through savemgr's store.c (vendored): reads of all 256 blocks into RAM, writes of the changed
   blocks only (data -> FAT -> directory -> root), each read back and compared, the root re-read first to catch
   a swapped VMU.  Also the vmuapi.h hooks that savemgr's net.c provides there. */
#include <kos.h>
#include <string.h>
#include "mgr_vmuplat.h"
#include "vmuapi.h"
#include "store.h"

void vmuplat_init(void) { store_poll(); }

int vmuplat_commit(int s, const uint8_t *img, uint32_t base_crc, int *blocks, uint32_t *new_crc, const char **err)
{
    return vmuplat_commit_progress(s, img, base_crc, blocks, new_crc, err, NULL, NULL, 0);
}

/* the store's lock is recursive: held across the load and the copy, so that the copy is the image just read */
int vmuplat_read(int s, uint8_t *img, uint32_t *crc, vmuplat_progress_t cb, void *ctx)
{
    int r;
    store_lock();
    r = store_load(s, cb, ctx);
    if (r == 0) {
        memcpy(img, g_slot[s].img, VMU_IMAGE_SIZE);
        *crc = g_slot[s].crc;
    }
    store_unlock();
    return r == 0 ? 200 : r == ST_ERR_NO_VMU ? 404 : 503;
}

int vmuplat_commit_progress(int s, const uint8_t *img, uint32_t base_crc, int *blocks, uint32_t *new_crc, const char **err,
                            vmuplat_progress_t cb, void *ctx, int fresh)
{
    int r = 0;
    store_lock();                               /* recursive: the load and the commit see the same VMU */
    if (fresh) r = store_load(s, NULL, NULL);   /* the VMU itself, not the copy: its CRC is what store_commit_if checks */
    if (r == 0) r = store_commit_if(s, img, base_crc, cb, ctx);
    store_unlock();
    *blocks = r >= 0 ? r : 0;
    *new_crc = g_slot[s].crc;
    switch (r) {
    case ST_ERR_CHANGED: *err = "the VMU changed before writing"; return 412;
    case ST_ERR_REPLACED: *err = "the VMU was replaced"; return 412;
    case ST_ERR_NO_VMU: *err = "no VMU"; return 404;
    case ST_ERR_READ: *err = "cannot read the VMU"; return 503;
    default:
        if (r >= 0) { *err = NULL; return 200; }
        *err = "write / verify failed";
        return 500;
    }
}

uint32_t vmuplat_poll(void) { return store_poll(); }

void vmuplat_state(int s, int *present, int *have_crc, uint32_t *crc)
{
    store_lock();
    *present = g_slot[s].present;
    *have_crc = g_slot[s].present && g_slot[s].loaded;
    *crc = g_slot[s].crc;
    store_unlock();
}

int vmuplat_unreadable(int s)
{
    int r;
    store_lock();
    r = g_slot[s].present && !g_slot[s].loaded && g_slot[s].load_error != 0;
    store_unlock();
    return r;
}

/* ---- vmuapi hooks (savemgr net.c) ---- */

int vmuapi_slot(int s, vmuapi_slot_t *info, uint8_t *img)
{
    int present = 0, readable = 0;
    uint32_t crc = 0;
    int r = store_snapshot(s, img, &present, &readable, &crc);
    info->present = present;
    info->readable = readable;
    info->crc = crc;
    return present ? r : 0;
}

/* vmucore's work areas are one set: the same (recursive) lock as store.c */
void vmuapi_core_lock(void) { store_lock(); }
void vmuapi_core_unlock(void) { store_unlock(); }
void vmuapi_timestamp(uint8_t ts[8]) { store_now_timestamp(ts); }
