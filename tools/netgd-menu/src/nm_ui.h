/* The menu's state machine and screens (design 7).  One call of nm_ui_step() is one frame: read the
   buttons, advance the state, draw, present.  Everything here is platform independent. */
#ifndef NM_UI_H
#define NM_UI_H
#include "nm.h"
#include "nm_screen.h"
#include "nm_input.h"
#include "nm_list.h"
#include "nm_scan.h"
#include "nm_launch.h"
#include "nm_art.h"
#include "nm_sd.h"
#include "nm_tools.h"
#include "nm_store.h"
#include "nm_order.h"
#include "nm_region.h"
#include "nm_gdtex.h"
#include "ngtp_srv.h"
#include "fwctl.h"
#include "ng_btnguard.h"

/* The game / disc launch hand-off at start (Information: A switches it).  The plain menu: NM_HANDOFF_BIOS (arch_menu; under
   GDmenu's boot its vector hook makes that a reset, R242/R245).  The DC TOOLBOX build: NM_HANDOFF_REBOOT (arch_reboot) - as
   the power-on menu (GDEMU.ini reset_goto = its folder) there is no GDmenu hook and arch_menu stays in the stock BIOS menu,
   while the restart started the game (LOG R270 B-2, B-3).  START's "BIOS menu" is always NM_HANDOFF_BIOS. */
#ifndef NM_HANDOFF_DEFAULT
#if NM_IS_TOOLBOX
#define NM_HANDOFF_DEFAULT 1            /* NM_HANDOFF_REBOOT */
#else
#define NM_HANDOFF_DEFAULT 0            /* NM_HANDOFF_BIOS */
#endif
#endif
#ifndef NM_SHOW_SLOT1
#define NM_SHOW_SLOT1 0
#endif
/* 1: the patched net_tcp.c (tools/kos-patches) is linked in (make tcpfix).  The NGTP window is 16 KiB x 1 in both builds for
   now (see NGTP_WANT_TCPFIX in ngtp_srv.h); make NM_WANT=... NM_DEPTH=... overrides it.  As netgd-t2's T2_TCPFIX. */
#ifndef NM_TCPFIX
#define NM_TCPFIX 0
#endif

typedef enum {
    NM_S_BOOT = 0,
    NM_S_NOFW,
    NM_S_NOSD,
    NM_S_LIST,
    NM_S_INFO,
    NM_S_LAUNCH,                        /* mounting the chosen game, waiting for READY */
    NM_S_DIALOG,                        /* a message after a failed launch */
    NM_S_CONFIRM_BIOS,                  /* START: really go back to the BIOS menu? */
    NM_S_HANDOFF,                       /* "Starting ..." shown; the BIOS gets control after a short pause */
    NM_S_NET_IDLE,                      /* the transfer screen: waiting for the PC (design 7.2 RECV_IDLE) */
    NM_S_NET_BUSY,                      /* inside one operation (RECV_BUSY) */
    NM_S_NET_CONFIRM,                   /* the PC asked for force on a protected folder (CONFIRM) */
    NM_S_FATAL,                         /* a terminal message (the write session could not be closed) */
    NM_S_TOOLS,                         /* X: the Tools menu (information, SD / VMU Manager, dcload-ip, back) */
    NM_S_TOOL_LOAD,                     /* "Loading ..." presented; the next frame reads the tool and gives everything back */
    NM_S_TOOL_EXEC,                     /* "Starting ..." shown; arch_exec after a short pause */
    NM_S_DISCS                          /* R279: A on a multi-disc row: choose the disc (A starts it, B back) */
} nm_state_id_t;

/* the rows of the Tools menu; NM_TI_GDMENU ("GDmenu (folder 01)") only in the DC TOOLBOX build, from the list, when folder 01
   holds an image that is not a DC TOOLBOX; NM_TI_SORT (the list order, R278) only from the list: a row that is not offered is
   not drawn and the cursor skips it */
enum { NM_TI_INFO = 0, NM_TI_NGMGR, NM_TI_DCLOAD, NM_TI_GDMENU, NM_TI_SORT, NM_TI_BACK, NM_TI_COUNT };
#define NM_TOOL_EXEC_PAUSE_MS 700       /* the "Starting ..." screen (size and CRC-32 of the image) stays this long */

/* NM_DLG_NOPOS: NetGD b4 (positional 52 82) cannot be given this folder (fw_pos_err: the NM_FWPOS_* reason) */
typedef enum { NM_DLG_NOIMAGE = 0, NM_DLG_INCOMPLETE, NM_DLG_FWERR, NM_DLG_NOTREADY, NM_DLG_NOPOS } nm_dialog_t;

typedef struct nm_ui {
    int state;
    int boot_stage;
    nm_screen_t scr;
    nm_input_t in;
    uint32_t now;
    uint32_t events;                    /* button events of this frame */
    int controller;                     /* a controller was seen at the last frame */

    nm_list_t list;
    nm_scan_t scan;
    nm_ini_t ini;
    int cursor, top;                    /* rows of `order` (R278: the display order), not list indexes */
    nm_order_t order;                   /* the rows: favourites pinned, the sort mode (nm_order.h) */
    int cursor_row0;                    /* the cursor stays on row 0 across re-sorts until it is moved or set */
    int disc_group;                     /* NM_S_DISCS: the group (order.grp index; the scan waits meanwhile) ... */
    int disc_cursor;                    /* ... and the disc under the cursor (0 .. n-1) */
    char cursor_folder[NM_FOLDER_MAX + 1];
    int scan_gen_seen;

    ng_fwinfo_t fw;
    uint32_t gdemu_fw;                  /* the 52 00 firmware word (0 = not answered) */
    ng_fwstack_t stack;                 /* E0 09, read on entering the info screen (FW_CAP_STACK only) ... */
    int stack_ok;                       /* ... 1 when it answered */
    int handoff_mode;
    int lang_mode;                      /* NM_LANG_*: the Information screen's X; kept in the settings store (R277: store.cur.lang,
                                           saved on leaving the Information screen; RAM only on a firmware without FW_CAP_SDW) */
    int console_lang;                   /* nm_plat_console_lang() at the start: 1 Japanese, 0 other, -1 unreadable */
    char why[96];                       /* NOSD / NOFW: the reason */

    char msg[NM_COLS + 1];              /* a one-line message in the status row ... */
    uint32_t msg_until;                 /* ... until this time (ms) */
    /* the transfer screen */
    ngtp_srv_t srv;
    char ip[24];
    uint16_t code;
    uint32_t idle_ms;                   /* leave the transfer screen after this long without a request (session open) */
    int tcpfix;                         /* the window below is the tcpfix one (nm_ui_set_tcpfix) */
    uint32_t want_bytes;                /* the NGTP window: the largest WANT ... */
    int depth;                          /* ... and how many are outstanding (ngtp_srv_set_window) */
    int net_log_row;                    /* the next row of the bring-up steps on the "Starting network" screen */
    int net_starting;                   /* that screen is up (the state is still NM_S_LIST): the view shows the grid */
    char log[5][NM_COLS + 1];           /* the last NGD: lines worth showing */
    int nlog;
    ng_ui_t prog;                       /* the last progress report ... */
    char prog_op[16], prog_file[64];    /* ... and copies of its strings */
    int prog_valid;
    char confirm_what[16], confirm_folder[NM_FOLDER_MAX + 1];
    uint32_t confirm_since;
    char fatal[NM_COLS + 1];
    int b_wait_release;                 /* B stopped an operation ("Stop safely"): ignore B until it is released (R104 D) */
    ng_btnguard_t bguard;               /* B counts only after it was seen released (a pad can report it all the time) */
    ng_btnguard_t aguard, sguard;       /* the same for A and START */
    uint32_t pad_id;                    /* the pad of the last frame (0 = none, or a status no real pad produces) */
    ng_holdconfirm_t confirm_a;         /* the force question: A released, then held */
    uint32_t confirm_max_ms;            /* no answer: refused after this long */

    int sd_mounted;                     /* the light mount is active */
    nm_sd_t sd;                         /* how the card is opened for reading (b4: the keyed ARM, nm_sd.h) */
    nm_store_t store;                   /* the settings on the card (/NETGD/MENU.DAT, nm_store.h, R277) */
    nm_art_t art;                       /* the box art of the game under the cursor (step 11) */
    int art_layout;                     /* a picture has been shown: the list rows keep clear of the art block from now on */
    nm_launch_t launch;
    int dialog;                         /* nm_dialog_t */
    int fw_pos_err;                     /* NM_DLG_NOPOS: the NM_FWPOS_* code (0: a named folder) */
    unsigned fw_pos;                    /* the 52 82 position of the last launch on b4 (0: by number / name) */
    unsigned dlg_number;
    char dlg_folder[NM_FOLDER_MAX + 1];
    char start_msg[NM_COLS + 1];        /* HANDOFF: the line shown */
    int handoff_target;                 /* HANDOFF: NM_HANDOFF_* */
    uint32_t handoff_since;
    uint32_t handoff_wait;              /* HANDOFF: the message stays this long (ms) before the hand-off */
    /* R297: a disc of another region (nm_region.h) */
    unsigned console_region;            /* nm_plat_console_region() at the start: NM_AREA_* bit, 0 unknown */
    int direct;                         /* the launch under way starts the disc directly (NM_HANDOFF_DIRECT) */
    unsigned direct_area;               /* ... the disc's area bits (from the card) */
    uint8_t direct_ip[NM_GT_IP];        /* ... the IP.BIN header read from the card before the mount */
    int direct_err;                     /* the last direct start that gave up: NM_RB_E_* (0 none) */

    /* the Tools menu (nm_tools.h) */
    int tools_cursor;                   /* NM_TI_* */
    int tools_from;                     /* the state X came from (NM_S_LIST, NM_S_NOFW, NM_S_NOSD); B goes back there */
    nm_tool_t tools[NM_TOOL_COUNT];     /* probed on entering the menu */
    int tool_id, tool_src;              /* the start in progress: NM_TOOL_*, NM_TSRC_* */
    void *tool_buf;                     /* the card's copy, read into RAM (nm_plat_tool_alloc) */
    const uint8_t *tool_img;            /* what is started (tool_buf or the built-in copy) ... */
    uint32_t tool_size, tool_crc;       /* ... its size (whole words) and CRC-32 (shown) */
    uint32_t tool_since;                /* NM_S_TOOL_EXEC: when the screen came up */
    char tool_trace[64];                /* the teardown steps before the start, in order (the host tests read it) */
} nm_ui_t;

void nm_ui_init(nm_ui_t *ui);
/* the screens' language: NM_LANG_AUTO follows the console (Japanese only when it says Japanese), or one chosen */
enum { NM_LANG_AUTO = 0, NM_LANG_JA, NM_LANG_EN };
/* 1 when the screens are in English (the view's choice; the grid is always English) */
int nm_ui_english(const nm_ui_t *ui);
/* the NGTP window for stock KOS TCP (0: NGTP_WANT_STOCK x NGTP_DEPTH_STOCK) or the patched one (1: NGTP_WANT_TCPFIX x
   NGTP_DEPTH_TCPFIX); nm_ui_init calls it with NM_TCPFIX.  Used from the next network start. */
void nm_ui_set_tcpfix(nm_ui_t *ui, int tcpfix);
void nm_ui_step(nm_ui_t *ui);

/* the 4-digit pass code a seed gives (0000..9999) */
uint16_t nm_ui_code_from_seed(uint32_t seed);

/* the "Reset: ..." line for a reset_goto value (design 6.4) */
void nm_ui_reset_text(unsigned reset_goto, char *out, size_t n);
/* the same for the DC TOOLBOX build: self = its folder number when known (0: not known), slot1_gdmenu = folder 01 holds an
   image that is not a DC TOOLBOX (nm_ui.c) */
void nm_ui_reset_text_toolbox(unsigned reset_goto, unsigned self, int slot1_gdmenu, char *out, size_t n);
/* the "Reset: ..." line this build and card give (one of the two above), for the view (nm_view.c) */
void nm_ui_reset_line(const nm_ui_t *ui, char *out, size_t n);

#endif
