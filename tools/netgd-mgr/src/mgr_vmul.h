/* The local VMU backup screen of netgd-mgr (LOG R276): VMU images backed up to the SD card and restored from it with the
   pad alone, without a PC (also in the loop without a network).

   - Opened with D-pad DOWN on the main screen, only while no approval waits or runs, no job / image job / VMU write runs
     and no PC request is inside the SD or VMU routes.  While it is open the API answers /api/sd/..., /api/vmu/... and
     /api/session/... with 409 busy (mgr_vmul_http_begin, called by mgr_route).
   - The SD card goes through the same SD write session as the PC's requests (mgr_session_arm: the 52 00 gate, NetGD b4
     with VERSION caps bit 5, device 1 only while INFO says armed, the guard): without it the screen says it is unavailable.
   - Backups: raw 131072-byte VMU images in /NETGD/VMU/, 8.3 names: A1_00007.BIN (slot, sequence), the pre-restore
     backup A1R00008.BIN (the same sequence; "A1_00008R" would not be 8.3).  Written as ~NGTMP.$$$, read back (NetGD's
     VERIFY or over G1) and CRC compared, then renamed.  All are kept; more than MGR_VMUL_WARN: a warning.
   - Restore: the file is checked (size, root block, vc_check), the target slot chosen (its file count, whether its format
     date is the backup's), identical: nothing written; else a verified pre-restore backup of the target FIRST, hold A
     2 s (the blocks that change are shown), the VMU commit (vmuplat_commit: the changed blocks, each read back, guarded
     by the CRC read before the confirmation: a swapped VMU is refused), then the whole VMU read again and compared.
     A failure: the VMU may be inconsistent, hold A to retry or hold X to put the pre-restore backup back.  A target that
     cannot be read (no pre-restore backup possible) needs a second hold of A.
   The screen's text rows (mgr_plat_draw, rows 0..14, row 0 starts with MGR_VMUL_TAG) are what the host tests read; the
   new look draws them (mgr_vmul_view.c). */
#ifndef MGR_VMUL_H
#define MGR_VMUL_H
#include <stdint.h>
#include "mgr.h"

#define MGR_VMUL_DIR       "/NETGD/VMU"
#define MGR_VMUL_TAG       "VMU BACKUP"
#define MGR_VMUL_MAX       400          /* backups listed (all are counted) */
#define MGR_VMUL_WARN      100          /* more than this: the list says so */
#define MGR_VMUL_HOLD_MS   2000u        /* A (or X) held this long confirms a VMU write */
#define MGR_VMUL_LIST_ROWS 9            /* rows 2..10 */
#define MGR_VMUL_REPEAT_DELAY_MS  300u  /* UP / DOWN held on a list: again after this (netgd-menu NM_REPEAT_DELAY_MS) */
#define MGR_VMUL_REPEAT_PERIOD_MS 80u   /* ... and then every this (NM_REPEAT_PERIOD_MS) */
#define MGR_VMUL_SEQ_MAX   99999u

/* the screens (row 0: "VMU BACKUP: <name>") */
enum { VL_OFF = 0, VL_UNAVAIL, VL_LIST, VL_BUSY, VL_DONE, VL_ERROR, VL_TARGET, VL_UNREAD, VL_CONFIRM, VL_SAME, VL_FAIL, VL_N };
/* why it did not open */
enum { VL_OPEN_OK = 0, VL_OPEN_PROMPT, VL_OPEN_JOB, VL_OPEN_PC, VL_OPEN_LEAVING, VL_OPEN_ALREADY };

/* the pure decision (tests) */
int mgr_vmul_decide(int approval_pending, int job_busy, int pc_requests, int leaving);
const char *mgr_vmul_state_name(int st);
/* UI thread (D-pad DOWN on the main screen): open it; VL_OPEN_*, a refusal is a note on the main screen */
int mgr_vmul_open(void);
/* UI thread, every pad look while it is open: the pad id (0 = none or an implausible status) and the buttons (MGR_BTN_*).
   Long work (VMU reads and writes, SD writes) runs here, drawing its progress itself. */
void mgr_vmul_pad(uint32_t pad, uint32_t buttons, uint32_t now_ms);
int mgr_vmul_active(void);
int mgr_vmul_state(void);
/* mgr_ui_render: 1 = the local screen drew this frame's rows */
int mgr_vmul_draw(void);
/* mgr_route: -1 = refused (409 busy in rs), 0 = not an SD / VMU / session request, 1 = counted (call _end) */
int mgr_vmul_http_begin(const mgr_req_t *rq, mgr_resp_t *rs);
void mgr_vmul_http_end(int counted);
/* main_kos.c's loop without a network (no worker): 1 = draw a frame now.  Keeps the SD session alive (INFO) and looks
   for VMUs plugged in or out while the screen is open */
int mgr_vmul_idle_tick(void);

/* what the tests look at (/api/test/vmul) */
typedef struct {
    int state, cursor, items, backups, files_total, wrote, armed_here, pre_done, blocks, changed;
    unsigned next_seq;
    char last_file[16], pre_file[16], error[64];
} mgr_vmul_info_t;
void mgr_vmul_info(mgr_vmul_info_t *out);
/* the item names of the list as the rows show them (index i), "" past the end */
void mgr_vmul_item(int i, char *out, size_t n);

#endif
