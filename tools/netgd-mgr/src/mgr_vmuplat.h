/* The VMUs themselves, under the vendored savemgr API (third_party/savemgr/vmuapi.c):
   KOS: src/vmu_kos.c on savemgr's store.c (maple, data -> FAT -> directory -> root, read back and compared);
   host: host/vmu_host.c (eight images in RAM).  Both also provide vmuapi.h's hooks (vmuapi_slot, the locks, ...). */
#ifndef MGR_VMUPLAT_H
#define MGR_VMUPLAT_H
#include <stdint.h>

void vmuplat_init(void);
/* write img to slot s if its version is still base_crc.  Returns an HTTP status: 200 written (*blocks, *new_crc),
   412 the VMU changed / was replaced, 404 no VMU, 503 unreadable, 500 write / verify failed; *err = a message */
int vmuplat_commit(int s, const uint8_t *img, uint32_t base_crc, int *blocks, uint32_t *new_crc, const char **err);
/* slots plugged in or out since the last call (bit s) */
uint32_t vmuplat_poll(void);
/* what an event says about slot s: present, and the version if it was read (else *have_crc = 0) */
void vmuplat_state(int s, int *present, int *have_crc, uint32_t *crc);

/* 1: slot s holds a VMU whose last read failed (present, not readable) */
int vmuplat_unreadable(int s);

/* The local VMU backup screen (mgr_vmul.c).  cb (may be NULL): done / total blocks, as savemgr's store_progress_t.
   read: all 256 blocks read from the VMU again now (not the copy in RAM) -> img and its CRC; 200, 404 no VMU, 503 unreadable.
   commit_progress: vmuplat_commit (the same verified, CRC-guarded changed-blocks write) with progress; fresh: the whole
   VMU is read again first and its CRC must be base_crc (not the copy in RAM: R276 addendum). */
typedef void (*vmuplat_progress_t)(int done, int total, void *ctx);
int vmuplat_read(int s, uint8_t *img, uint32_t *crc, vmuplat_progress_t cb, void *ctx);
int vmuplat_commit_progress(int s, const uint8_t *img, uint32_t base_crc, int *blocks, uint32_t *new_crc, const char **err,
                            vmuplat_progress_t cb, void *ctx, int fresh);

#endif
