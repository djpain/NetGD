/* Host build: the test route of the local VMU backup screen (src/mgr_vmul.c), /api/test/vmul?op=...
     open                    as D-pad DOWN on the main screen does (mgr_vmul_open)
     main_down               D-pad DOWN through the main screen's pad code (mgr_ui_pad, the real button guard)
     key&b=A|B|X|Y|START|UP|DOWN|LEFT|RIGHT     one press and release on the screen
     hold&b=A|X&ms=N         the button held N ms (then released)
     fault&fail_block=k&pull_block=k            the next VMU commit fails / loses its VMU at its k-th block (-1 never)
     clock&vt=N              the virtual pad time (below) from now on: N
     vmu_get&slot=a1         the VMU's image (binary);  vmu_set&slot=a1 (PUT, 131072 bytes): a VMU holding it
     state                   the screen (rows, the core's info)
   The screen's pad time is virtual here (it starts far from 0 and only moves with the presses), so the 2 s hold costs no
   wall time; the long work runs on this handler thread as it runs on the Dreamcast's UI thread. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mgr.h"
#include "mgr_plat.h"
#include "mgr_vmul.h"
#include "host.h"
#include "vmucore.h"

extern uint32_t host_buttons;

static uint32_t vt = 100000u;

static void feed(uint32_t buttons, uint32_t step)
{
    vt += step;
    mgr_vmul_pad(1, buttons, vt);
}

/* the button guard counts a button only after it was seen up for 120 ms (4 samples, 16 ms apart) */
static void released(void)
{
    for (int i = 0; i < 8; i++) feed(0, 20);
}

static uint32_t button(const char *b)
{
    static const struct { const char *n; uint32_t v; } t[] = {
        { "A", MGR_BTN_A }, { "B", MGR_BTN_B }, { "X", MGR_BTN_X }, { "Y", MGR_BTN_Y }, { "START", MGR_BTN_START },
        { "UP", MGR_BTN_UP }, { "DOWN", MGR_BTN_DOWN }, { "LEFT", MGR_BTN_LEFT }, { "RIGHT", MGR_BTN_RIGHT },
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (!strcmp(b, t[i].n)) return t[i].v;
    return 0;
}

static int slot_of(const char *v)
{
    static const char *const sl[8] = { "a1", "a2", "b1", "b2", "c1", "c2", "d1", "d2" };
    for (int i = 0; i < 8; i++) if (!strcmp(v, sl[i])) return i;
    return -1;
}

static void state_json(mgr_resp_t *rs, int code)
{
    mgr_vmul_info_t in;
    jw_t *j;
    mgr_ui_render();
    mgr_vmul_info(&in);
    j = rs_json(rs, 200);
    jw_int(j, "code", code);
    jw_bool(j, "active", mgr_vmul_active());
    jw_str(j, "state", mgr_vmul_state_name(in.state));
    jw_int(j, "cursor", in.cursor);
    jw_int(j, "items", in.items);
    jw_int(j, "backups", in.backups);
    jw_int(j, "files_total", in.files_total);
    jw_bool(j, "wrote", in.wrote);
    jw_bool(j, "armed_here", in.armed_here);
    jw_bool(j, "pre_done", in.pre_done);
    jw_int(j, "blocks", in.blocks);
    jw_int(j, "changed", in.changed);
    jw_int(j, "next_seq", (int)in.next_seq);
    jw_str(j, "last_file", in.last_file);
    jw_str(j, "pre_file", in.pre_file);
    jw_str(j, "error", in.error);
    jw_int(j, "vmu_reads", host_vmu_reads);
    jw_int(j, "fresh_commits", host_vmu_fresh_commits);
    jw_arr(j, "rows");
    for (int i = 0; i < 18; i++) jw_str(j, NULL, host_screen[i]);
    jw_end(j);
    jw_arr(j, "list");
    for (int i = 0; i < in.items && in.state != VL_TARGET; i++) {
        char t[64];
        mgr_vmul_item(i, t, sizeof t);
        jw_str(j, NULL, t);
    }
    jw_end(j);
    jw_int(j, "overflow", host_overflow);
    jw_str(j, "overflow_text", host_overflow_text);
}

void host_vmul_route(mgr_req_t *rq, mgr_resp_t *rs)
{
    char op[24] = "", v[32] = "";
    int code = -1;
    rq_query(rq, "op", op, sizeof op);
    if (!strcmp(op, "open")) {
        code = mgr_vmul_open();
    } else if (!strcmp(op, "main_down")) {
        host_buttons = 0;
        for (int i = 0; i < 10; i++) { mgr_ui_pad(); mgr_sleep_ms(20); }
        host_buttons = MGR_BTN_DOWN;
        mgr_ui_pad();
        host_buttons = 0;
        mgr_ui_pad();
    } else if (!strcmp(op, "key")) {
        uint32_t b;
        rq_query(rq, "b", v, sizeof v);
        if (!(b = button(v))) { rs_err(rs, 400, "bad_param", "b=A|B|X|Y|START|UP|DOWN|LEFT|RIGHT"); return; }
        released();
        feed(b, 20);
        feed(0, 20);
    } else if (!strcmp(op, "hold")) {
        uint32_t b, ms = 2000;
        uint64_t m = 0;
        rq_query(rq, "b", v, sizeof v);
        if (!(b = button(v))) { rs_err(rs, 400, "bad_param", "b=A|X"); return; }
        if (rq_query_u64(rq, "ms", &m) > 0) ms = (uint32_t)m;
        released();
        feed(b, 20);
        for (uint32_t t = 0; t + 100 <= ms; t += 100) feed(b, 100);
        if (!rq_flag(rq, "keep")) feed(0, 20);
    } else if (!strcmp(op, "raw")) {          /* one look at the pad with these buttons down (b= absent: none) */
        uint64_t m = 20;
        rq_query(rq, "b", v, sizeof v);
        rq_query_u64(rq, "ms", &m);
        feed(button(v), (uint32_t)m);
    } else if (!strcmp(op, "clock")) {        /* the screen's virtual pad time from now on (vt=N, 32-bit: its wrap) */
        uint64_t m = 0;
        if (rq_query_u64(rq, "vt", &m) > 0) vt = (uint32_t)m;
    } else if (!strcmp(op, "fault")) {
        if (rq_query(rq, "fail_block", v, sizeof v) > 0) host_vmu_fail_block = atoi(v);
        if (rq_query(rq, "pull_block", v, sizeof v) > 0) host_vmu_pull_block = atoi(v);
    } else if (!strcmp(op, "vmu_get")) {
        int s;
        uint8_t *img = (uint8_t *)malloc(VMU_IMAGE_SIZE);
        rq_query(rq, "slot", v, sizeof v);
        s = slot_of(v);
        if (!img || host_vmu_get(s, img)) { free(img); rs_err(rs, 404, "no_vmu", "no VMU in that slot"); return; }
        rs_json(rs, 200);
        rs->jw.depth = 0;
        buf_reset(&rs->body);
        rs->bin = img;
        rs->binlen = VMU_IMAGE_SIZE;
        rs->ctype = "application/octet-stream";
        return;
    } else if (!strcmp(op, "vmu_set")) {
        int s;
        rq_query(rq, "slot", v, sizeof v);
        s = slot_of(v);
        if (s < 0 || rq->blen != VMU_IMAGE_SIZE) { rs_err(rs, 400, "bad_param", "slot and a 131072-byte body"); return; }
        host_vmu_set(s, rq->body);
        mgr_vmu_poll();
    } else if (!strcmp(op, "trcheck")) {
        int mgr_vmul_view_selfcheck(char *bad, size_t bn);       /* mgr_vmul_view.c */
        char bad[128] = "";
        jw_t *j = rs_json(rs, 200);
        jw_int(j, "bad", mgr_vmul_view_selfcheck(bad, sizeof bad));
        jw_str(j, "last", bad);
        return;
    } else if (strcmp(op, "state")) {
        rs_err(rs, 400, "bad_param", "op=open|main_down|key|hold|raw|clock|fault|vmu_get|vmu_set|state");
        return;
    }
    state_json(rs, code);
}
