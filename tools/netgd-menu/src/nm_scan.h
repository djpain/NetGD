/* Scanning the SD card for games (design 6.2): read-only FatFs on the light mount, one folder per step. */
#ifndef NM_SCAN_H
#define NM_SCAN_H
#include "nm.h"
#include "nm_list.h"
#include "nm_cfgparse.h"
#include "ngfs.h"

enum { NM_SCAN_IDLE = 0, NM_SCAN_RUNNING, NM_SCAN_DONE, NM_SCAN_ABORTED };

typedef struct {
    nm_list_t *list;
    nm_ini_t ini;
    int have_ini;                   /* GDEMU.INI was found */
    char default_image[NG_PATH_BUF];/* GDEMU.CFG image= (normalised), "" = none */
    int state;
    int next;                       /* index of the next folder to look into */
    int total;                      /* folders at the start of the scan (for "n/total") */
    int fail_streak;                /* consecutive folders that could not be read */
    int failed;                     /* folders marked NM_ST_ERROR */
    int generation;                 /* +1 whenever an item is removed from the list (indexes moved) */
    int show_slot1;                 /* -DNM_SHOW_SLOT1=1: list folder 01 as well */

    /* NM_SCAN_TOOLBOX (the DC TOOLBOX build): which folder is this Toolbox, and what is in folder 01.  The rule is the
       one netgd-mgr's "back" uses to find the Toolbox (mgr_back.c find_toolbox): a folder with NETGD-MGR.TAG whose
       image's IP.BIN title is NM_TOOLBOX_TITLE, exactly one on the card.  Here it is told only when the whole card was
       seen: the scan finished with no unreadable folder, no truncated list, no dropped duplicate number, and no tagged
       folder whose title could not be read; anything else leaves it unknown (never a guess). */
    int toolbox;                    /* NM_SCAN_TOOLBOX was given */
    char slot1[NM_FOLDER_MAX + 1];  /* the root's first folder numbered 1 as listed ("01"), "" = none */
    int slot1_flags;                /* NM_F_TAGGED / NM_F_TOOLBOX / NM_F_TBUNSURE of folder 01 (root pass) */
    int slot1_image;                /* folder 01 holds a .gdi, .cdi or .cue (root pass) */
    int self_found;                 /* the scan finished and told the Toolbox's folder (taken out of the list) */
    unsigned self_number;           /* its number (0: a named folder) */
    char self_folder[NM_FOLDER_MAX + 1];
} nm_scan_t;

#define NM_SCAN_SLOT1   0x01        /* list folder 01 as well (NM_SHOW_SLOT1) */
#define NM_SCAN_TOOLBOX 0x02        /* the DC TOOLBOX build: find its own folder (above) and look into folder 01 */

/* The root pass: folders, GDEMU.INI, GDEMU.CFG; sorts the list.  0 ok, -1 the root could not be read
   (state ABORTED).  The volume must be mounted with ngfs_mount_light.  nm_scan_begin2 takes NM_SCAN_* flags;
   nm_scan_begin(.., show_slot1) is nm_scan_begin2 without NM_SCAN_TOOLBOX. */
int nm_scan_begin(nm_scan_t *sc, nm_list_t *list, int show_slot1);
int nm_scan_begin2(nm_scan_t *sc, nm_list_t *list, int flags);
/* Look into one folder.  1 = more to do, 0 = finished, -1 = stopped after 3 unreadable folders in a row. */
int nm_scan_step(nm_scan_t *sc);

#endif
