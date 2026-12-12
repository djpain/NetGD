/* netgd-menu: common definitions.  Design: docs/design/menu-app.md.
   Nothing here has run on a Dreamcast. */
#ifndef NM_H
#define NM_H

#include <stdint.h>
#include <stddef.h>

#define NM_VERSION "0.1.0"
/* The name of the tools disc (make toolsdisc): its IP.BIN software name, name.txt and on-screen title.  The ONE definition:
   the Makefile reads it from here (TOOLBOX_TITLE).  netgd-mgr knows it too (MGR_SELF_TITLE_TOOLS in tools/netgd-mgr/src/mgr.h,
   the folder mark): change both together. */
#define NM_TOOLBOX_TITLE "DC TOOLBOX"
/* the title row: the menu's own name, or the tools disc's (make TOOLS=1 passes -DNM_TOOLBOX=1) */
#if defined(NM_TOOLBOX) && NM_TOOLBOX
#define NM_APP_TITLE NM_TOOLBOX_TITLE
#define NM_IS_TOOLBOX 1                 /* its own folder hidden, "GDmenu (folder 01)" in Tools, the Reset text (nm_ui.c) */
#else
#define NM_APP_TITLE "NetGD Menu"
#define NM_IS_TOOLBOX 0
#endif

#define NM_MAX_GAMES    1024
#define NM_FOLDER_MAX   96      /* longest folder name kept (buffers hold one more) */
#define NM_TITLE_MAX    64
#include "ng_btnguard.h"

#define NM_COLS         53
#define NM_ROWS         20
/* Left / Right, L / R move the cursor by this many games: the rows the screen shows (nm_view.h NM_VIEW_ROWS, the new look
   shows 7).  The grid keeps its 15 list rows (nm_ui.c LIST_ROWS); a page of 15 skipped games the screen never showed (R273). */
#define NM_PAGE_ROWS    7

/* buttons: the bits nm_plat_buttons() returns */
#define NM_BTN_UP     0x0001u
#define NM_BTN_DOWN   0x0002u
#define NM_BTN_LEFT   0x0004u
#define NM_BTN_RIGHT  0x0008u
#define NM_BTN_A      0x0010u
#define NM_BTN_B      0x0020u
#define NM_BTN_X      0x0040u
#define NM_BTN_Y      0x0080u
#define NM_BTN_START  0x0100u
#define NM_BTN_LT     0x0200u
#define NM_BTN_RT     0x0400u
#define NM_BTN_ODD    0x8000u   /* nm_plat_pad only: the status is implausible; of the buttons only B is reported with it */
#define NM_PAD_IMPLAUSIBLE(b) ng_pad_implausible((b), NM_BTN_UP, NM_BTN_DOWN, NM_BTN_LEFT, NM_BTN_RIGHT, \
                                                 NM_BTN_A | NM_BTN_B | NM_BTN_X | NM_BTN_Y | NM_BTN_START)

typedef enum { NM_KIND_UNKNOWN = 0, NM_KIND_GDI, NM_KIND_CDI, NM_KIND_CUE } nm_kind_t;
typedef enum { NM_ST_UNSCANNED = 0, NM_ST_COMPLETE, NM_ST_PARTIAL, NM_ST_EMPTY, NM_ST_ERROR } nm_state_t;

#define NM_F_DEFAULT  0x01      /* the image= folder of GDEMU.CFG (protected by the receive core) */
#define NM_F_DUPLICATE 0x02     /* another folder has the same number (the one with fewer digits is kept) */
/* the toolbox build only (nm_scan NM_SCAN_TOOLBOX): what the scan found about the DC TOOLBOX disc in the folder */
#define NM_F_TAGGED   0x04      /* the folder holds NETGD-MGR.TAG */
#define NM_F_TOOLBOX  0x08      /* ... and its image's IP.BIN title is NM_TOOLBOX_TITLE */
#define NM_F_TBUNSURE 0x10      /* ... but the title could not be told (read error, a CUE image) */

typedef struct {
    uint16_t number;                    /* 0 = a named folder (mounted with MOUNT_NAME) */
    uint8_t kind, state, flags;
    char folder[NM_FOLDER_MAX + 1];
    char title[NM_TITLE_MAX + 1];
    /* R279: from the IP.BIN when the scan read it for the title (a GDI without GAME.CFG / NAME.TXT): disc n of m
       (0 = unknown) and the product number ("" = unknown) */
    uint8_t disc, discs;
    char product[11];
} nm_game_t;

#endif
