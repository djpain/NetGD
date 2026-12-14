/* Host test driver for netgd-menu's core.  Driven by test/run_tests.py.
     menu_host selftest                 pure functions (design 11.2 U1..U7; U8 is in the frame tests)
     menu_host ui <img> <sectors> --script "<events>" [--slots 2,3,5] [--ua] [--notready N] [--nofw] [--caps C] [--noimg]
                  [--rflip K] [--rflip-all] [--nocontroller] [--names A|B] [--stock] [--gdemu-version V] [--nolink N]
     menu_host serve <img> <sectors> --port P --code C [--tcpfix] ...   (the transfer screen on a localhost socket)
     menu_host gdtex | gtfuzz | pvrfuzz ...   the disc picture's reader and decoder on files in memory (test/gdtex_host.c)
        events: U D L R A B X Y S LT RT (press and release), hold:A:1200, t:500, scan, step, dump, rflipall, ua,
                nocontroller, controller, stuck, unstuck (--b-stuck: B reads down until "unstuck"),
                stuckA, stuckS, stuckR (A, START, A+B+X+Y+START read down until "unstuck")
                sdwtimeout (b4 ends the armed SD session by itself), sdwrefuse (ARM refused from now on)
        --caps 48: NetGD b4 (OGFW + SDW: device 1 only while armed); --sdw-refuse: every ARM is refused
        --no-prearm: the guards of A, B and START start as on the console (a release is needed first)
        --builtin ngmgr:N / dcload:N: a built-in copy of N bytes (the Tools menu); --nomem: no buffer for the card's copy;
        --exec-refuse: the start is refused (nm_plat_exec returns)
   Nothing here runs on a Dreamcast. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nm.h"
#include "nm_text.h"
#include "nm_slot.h"
#include "nm_cfgparse.h"
#include "nm_ipbin.h"
#include "nm_list.h"
#include "nm_input.h"
#include "ngtp.h"
#include "nm_ui.h"
#include "nm_order.h"
#include "nm_disc.h"
#include "nm_art.h"
#include "nm_netup.h"
#include "nm_net.h"
#include "crc32.h"
#include "nm_plat.h"
#include "plat_host.h"
#include "ngdev.h"
#include "simdisk.h"
#include "nm_fwpos.h"
#include "ngfs.h"
#include "ff.h"
#include "nm_region.h"

static int bad;

int gdtex_cmd(int argc, char **argv);       /* test/gdtex_host.c */
int gtfuzz_cmd(int argc, char **argv);
int pvrfuzz_cmd(int argc, char **argv);
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); bad++; } } while (0)
#define CHECK_STR(a, b) do { const char *a_ = (a), *b_ = (b); if (strcmp(a_, b_)) { printf("FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, a_, b_); bad++; } } while (0)

/* U1: the cases of common/discimg/src/slot.rs */
static void u1_slot(void)
{
    CHECK(nm_slot_number("01") == 1);
    CHECK(nm_slot_number("002") == 2);
    CHECK(nm_slot_number("1000") == 1000);
    CHECK(nm_slot_number("99") == 99);
    CHECK(nm_slot_number("0") == 0);
    CHECK(nm_slot_number("00") == 0);
    CHECK(nm_slot_number("0000") == 0);
    CHECK(nm_slot_number("1") == 0);
    CHECK(nm_slot_number("12345") == 0);
    CHECK(nm_slot_number("0a") == 0);
    CHECK(nm_slot_number("02 X") == 0);
    CHECK(nm_slot_number("") == 0);
    CHECK(nm_slot_number("0 2") == 0);
    CHECK(nm_slot_number("01.") == 0);
}

/* U2: the inputs and expectations of common/gamecfg/src/ini.rs tests */
static void ini(nm_ini_t *i, const char *t) { nm_ini_parse(i, t, strlen(t)); }

static void u2_ini(void)
{
    nm_ini_t i;
    ini(&i, "");
    CHECK(i.open_time == 500 && i.detect_time == 250 && i.reset_goto == 0 && !i.open_time_set && !i.detect_time_set);
    CHECK(nm_ini_ready_limit_ms(&i) == 10000);
    ini(&i, "open_time=700\ndetect_time=300\nimage_tests=0\nhigh_speed=1\nreset_goto=12\nread_limit=900\n");
    CHECK(i.open_time == 700 && i.detect_time == 300 && i.reset_goto == 12 && i.open_time_set && i.detect_time_set);
    CHECK(nm_ini_ready_limit_ms(&i) == 11000);
    ini(&i, "open_time=10\ndetect_time=99999\n");
    CHECK(i.open_time == 150 && i.detect_time == 5000);
    ini(&i, "open_time=150\ndetect_time=5000\n");
    CHECK(i.open_time == 150 && i.detect_time == 5000);
    ini(&i, "open_time=-5\n");
    CHECK(i.open_time == 150 && i.open_time_set);
    CHECK(nm_ini_ready_limit_ms(&i) == 10150);
    ini(&i, "reset_goto=9999"); CHECK(i.reset_goto == 9999);
    ini(&i, "reset_goto=10000"); CHECK(i.reset_goto == 0);
    ini(&i, "reset_goto=-1"); CHECK(i.reset_goto == 0);
    ini(&i, "reset_goto=0"); CHECK(i.reset_goto == 0);
    ini(&i, "# a comment\n; another\n[GDEMU]\n  Open_Time = 600  # trailing\nRESET_GOTO\t=\t3 ; trailing\n");
    CHECK(i.open_time == 600 && i.reset_goto == 3);
    ini(&i, "open_time=800\r\ndetect_time=400\r\nreset_goto=2");
    CHECK(i.open_time == 800 && i.detect_time == 400 && i.reset_goto == 2);
    ini(&i, "open_time\n=5\nopen_time=abc\nreset_goto=\ndetect_time=1x\nhigh_speed=0x1\n");
    CHECK(i.open_time == 500 && i.detect_time == 250 && i.reset_goto == 0 && !i.open_time_set && !i.detect_time_set);
    ini(&i, "reset_goto=2\nreset_goto=\"5\"\n");
    CHECK(i.reset_goto == 5);
    ini(&i, "open_time=500"); CHECK(nm_ini_ready_limit_ms(&i) == 10500);
    ini(&i, "detect_time=250"); CHECK(nm_ini_ready_limit_ms(&i) == 10250);
    ini(&i, "\xEF\xBB\xBFopen_time=700\nreset_goto=3\n");
    CHECK(i.open_time == 700 && i.reset_goto == 3 && i.open_time_set);
    ini(&i, "# \x93\xfa\x96\x7b\x8c\xea\nreset_goto=12 # \x82\xa0\nopen_time=600\n");
    CHECK(i.reset_goto == 12 && i.open_time == 600);
    ini(&i, "open_time=\x82\xa0\nreset_goto=5\n");
    CHECK(i.reset_goto == 5 && !i.open_time_set);
    ini(&i, "open_time=800\rdetect_time=400\rreset_goto=2\r");
    CHECK(i.open_time == 800 && i.detect_time == 400 && i.reset_goto == 2);
    ini(&i, "open_time=800\r\n\r\ndetect_time=400\n\rreset_goto=2");
    CHECK(i.open_time == 800 && i.detect_time == 400 && i.reset_goto == 2);
    ini(&i, "reset_goto=+7"); CHECK(i.reset_goto == 7);
    ini(&i, "reset_goto=1234567890"); CHECK(i.reset_goto == 0);
}

/* U3: GAME.CFG title and name.txt */
static void u3_titles(void)
{
    char t[80];
    const char *s;
    s = "# a game\ntitle = \"Skies of Arcadia (Disc 1)\"\nnext = \"Skies of Arcadia Disc 2\"\n";
    CHECK(nm_gamecfg_title(s, strlen(s), t, sizeof t) == 1); CHECK_STR(t, "Skies of Arcadia (Disc 1)");
    s = "[meta]\nnonsense\ntitle = \"ok\"\nnext = \n= 3\n";
    CHECK(nm_gamecfg_title(s, strlen(s), t, sizeof t) == 1); CHECK_STR(t, "ok");
    s = "title = \"Hash # Game\" # real comment\n";
    CHECK(nm_gamecfg_title(s, strlen(s), t, sizeof t) == 1); CHECK_STR(t, "Hash # Game");
    s = "title = Bare Words\n";
    CHECK(nm_gamecfg_title(s, strlen(s), t, sizeof t) == 1); CHECK_STR(t, "Bare Words");
    s = "title = \"unterminated\n";
    CHECK(nm_gamecfg_title(s, strlen(s), t, sizeof t) == 0);
    s = "Title = \"wrong case\"\n";
    CHECK(nm_gamecfg_title(s, strlen(s), t, sizeof t) == 0);
    s = "[disc]\ntitle=\"Section Is Skipped Only As A Line\"\n";
    CHECK(nm_gamecfg_title(s, strlen(s), t, sizeof t) == 1);
    s = "\xEF\xBB\xBFtitle = \"With BOM\"\r\nnext = \"x\"\r\n";
    CHECK(nm_gamecfg_title(s, strlen(s), t, sizeof t) == 1); CHECK_STR(t, "With BOM");
    s = "title = \"CRLF Title\"\r\n";
    CHECK(nm_gamecfg_title(s, strlen(s), t, sizeof t) == 1); CHECK_STR(t, "CRLF Title");
    s = "title = \"0123456789012345678901234567890123456789012345678901234567890123456789\"\n";
    CHECK(nm_gamecfg_title(s, strlen(s), t, sizeof t) == 1); CHECK(strlen(t) == 64);
    CHECK(nm_gamecfg_title("", 0, t, sizeof t) == 0);
    CHECK(nm_gamecfg_title("title = \"\"\n", 11, t, sizeof t) == 0);
    s = "title = \"Caf\xC3\xA9 \xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0\"\n";
    CHECK(nm_gamecfg_title(s, strlen(s), t, sizeof t) == 1); CHECK_STR(t, "Caf? ???");
    /* name.txt */
    s = "Crazy Taxi\r\nsecond line\r\n";
    CHECK(nm_nametxt_title(s, strlen(s), t, sizeof t) == 1); CHECK_STR(t, "Crazy Taxi");
    s = "\xEF\xBB\xBF  Spaced   Name  \n";
    CHECK(nm_nametxt_title(s, strlen(s), t, sizeof t) == 1); CHECK_STR(t, "Spaced Name");
    CHECK(nm_nametxt_title("", 0, t, sizeof t) == 0);
    CHECK(nm_nametxt_title("\n\nlater\n", 8, t, sizeof t) == 0);      /* only the first line counts */
}

/* U4: .gdi parsing and IP.BIN titles */
static void u4_ipbin(void)
{
    char name[64];
    unsigned ss;
    const char *g;
    uint8_t sec[2352];

    g = "3\r\n1 0 4 2352 track01.bin 0\r\n2 450 0 2352 track02.raw 0\r\n3 45000 4 2048 track03.bin 0\r\n";
    CHECK(nm_gdi_track3(g, strlen(g), name, sizeof name, &ss) == 1); CHECK_STR(name, "track03.bin"); CHECK(ss == 2048);
    g = "\xEF\xBB\xBF" "3\n1 0 4 2352 \"track 01.bin\" 0\n2 450 0 2352 track02.raw 0\n3 45000 4 2352 \"track 03.bin\" 0\n";
    CHECK(nm_gdi_track3(g, strlen(g), name, sizeof name, &ss) == 1); CHECK_STR(name, "track 03.bin"); CHECK(ss == 2352);
    g = "2\n1 0 4 2352 track01.bin 0\n2 450 0 2352 track02.raw 0\n";
    CHECK(nm_gdi_track3(g, strlen(g), name, sizeof name, &ss) == 0);
    g = "4\n1 0 4 2352 a.bin 0\n2 450 0 2352 b.raw 0\n4 45000 4 2048 d.bin 0\n";    /* no track 3: the LBA 45000 line */
    CHECK(nm_gdi_track3(g, strlen(g), name, sizeof name, &ss) == 1); CHECK_STR(name, "d.bin"); CHECK(ss == 2048);
    g = "3\n1 0 4 2352 a.bin 0\ngarbage line\n3 45000 4 1234 c.bin 0\n";           /* bad sector size */
    CHECK(nm_gdi_track3(g, strlen(g), name, sizeof name, &ss) == 0);
    g = "3\n3 45000 4 2048\n";                                                     /* too few fields */
    CHECK(nm_gdi_track3(g, strlen(g), name, sizeof name, &ss) == 0);
    CHECK(nm_gdi_track3("", 0, name, sizeof name, &ss) == 0);

    memset(sec, 0, sizeof sec);
    memcpy(sec, "SEGA SEGAKATANA ", 16);
    memset(sec + 0x80, ' ', 128);
    memcpy(sec + 0x80, "  CRAZY   TAXI", 14);
    CHECK(nm_ipbin_title(sec, 2048, 2048, name, sizeof name) == 1); CHECK_STR(name, "CRAZY TAXI");
    memset(sec, 0, sizeof sec);
    memcpy(sec + 16, "SEGA SEGAKATANA ", 16);
    memset(sec + 16 + 0x80, ' ', 128);
    memcpy(sec + 16 + 0x80, "SONIC ADVENTURE", 15);
    CHECK(nm_ipbin_title(sec, 2352, 2352, name, sizeof name) == 1); CHECK_STR(name, "SONIC ADVENTURE");
    CHECK(nm_ipbin_title(sec, 2352, 2048, name, sizeof name) == 0);                 /* read as 2048: no magic at 0 */
    memcpy(sec + 16, "SEGA SEGAKATANX ", 16);
    CHECK(nm_ipbin_title(sec, 2352, 2352, name, sizeof name) == 0);                 /* wrong magic */
    memcpy(sec + 16, "SEGA SEGAKATANA ", 16);
    memset(sec + 16 + 0x80, ' ', 128);
    CHECK(nm_ipbin_title(sec, 2352, 2352, name, sizeof name) == 0);                 /* blank title */
    CHECK(nm_ipbin_title(sec, 100, 2352, name, sizeof name) == 0);                  /* short read */
    memset(sec + 16 + 0x80, 0xA4, 128);
    CHECK(nm_ipbin_title(sec, 2352, 2352, name, sizeof name) == 1);                 /* non-ASCII -> '?' */
    CHECK(name[0] == '?');
}

/* U5 */
static void u5_text(void)
{
    char o[100];
    nm_text_clean(o, sizeof o, "  a \t b\r\nc  ", 12, 64); CHECK_STR(o, "a b c");
    nm_text_clean(o, sizeof o, "ab\xC3\xA9" "cd", 7, 64); CHECK_STR(o, "ab?cd");
    nm_text_clean(o, sizeof o, "\x82\xa0\x82\xa2", 4, 64); CHECK_STR(o, "????");   /* Shift-JIS: no UTF-8 lead byte, one '?' per byte */
    nm_text_clean(o, sizeof o, "abcdefghij", 10, 5); CHECK_STR(o, "abcde");
    nm_text_clean(o, sizeof o, "abcd efgh", 9, 5); CHECK_STR(o, "abcd");           /* no trailing space */
    nm_text_clean(o, sizeof o, "ab\0cd", 5, 64); CHECK_STR(o, "ab");                  /* stops at NUL */
    nm_text_clean(o, 4, "abcdefgh", 8, 64); CHECK_STR(o, "abc");                       /* dst size wins */
    CHECK(nm_text_clean(o, sizeof o, "   ", 3, 64) == 0);
    nm_text_fit(o, sizeof o, "short", 10); CHECK_STR(o, "short");
    nm_text_fit(o, sizeof o, "exactly10!", 10); CHECK_STR(o, "exactly10!");
    nm_text_fit(o, sizeof o, "this is too long", 10); CHECK_STR(o, "this is ..");
    CHECK(nm_text_fit(o, sizeof o, "this is too long", 10) == 10);
    nm_text_fit(o, sizeof o, "abc", 1); CHECK_STR(o, ".");
    nm_text_fit(o, sizeof o, "abcdef", 1); CHECK_STR(o, ".");
}

/* U6 */
static void u6_list(void)
{
    static nm_list_t l;
    nm_list_init(&l);
    nm_list_add(&l, "Zelda", 0);
    nm_list_add(&l, "1000", 1000);
    nm_list_add(&l, "03", 3);
    nm_list_add(&l, "alpha", 0);
    nm_list_add(&l, "002", 2);
    nm_list_add(&l, "02", 2);        /* duplicate number: "02" has fewer digits and stays */
    nm_list_add(&l, "10", 10);
    nm_list_sort(&l);
    CHECK(l.count == 6);
    CHECK_STR(l.items[0].folder, "02"); CHECK(l.items[0].flags & NM_F_DUPLICATE);
    CHECK_STR(l.items[1].folder, "03");
    CHECK_STR(l.items[2].folder, "10");
    CHECK_STR(l.items[3].folder, "1000");
    CHECK_STR(l.items[4].folder, "alpha");           /* named folders after, case-insensitive */
    CHECK_STR(l.items[5].folder, "Zelda");
    CHECK(l.duplicate == 2);
    CHECK_STR(l.items[0].title, "02");                /* the title starts as the folder name */
    CHECK(nm_list_find_folder(&l, "1000") == 3 && nm_list_find_folder(&l, "002") == -1);
    CHECK(nm_list_find_number(&l, 10) == 2 && nm_list_find_number(&l, 11) == -1);
    /* the limit */
    nm_list_init(&l);
    for (int i = 0; i < NM_MAX_GAMES + 5; i++) {
        char n[16];
        snprintf(n, sizeof n, "G%d", i);
        nm_list_add(&l, n, 0);
    }
    CHECK(l.count == NM_MAX_GAMES && l.truncated);
    CHECK(nm_list_add(&l, "", 0) == -1);
    {
        char longname[200];
        memset(longname, 'x', sizeof longname - 1);
        longname[sizeof longname - 1] = 0;
        nm_list_init(&l);
        CHECK(nm_list_add(&l, longname, 0) == -1 && l.count == 0);
    }
}

/* U7 */
static void u7_input(void)
{
    nm_input_t in;
    uint32_t t, ev, ups = 0, rights = 0;
    nm_input_init(&in);
    CHECK(nm_input_update(&in, 0, 0) == 0);
    CHECK(nm_input_update(&in, NM_BTN_A, 10) == NM_BTN_A);                          /* the rising edge */
    CHECK(nm_input_update(&in, NM_BTN_A, 20) == 0);                                 /* held: nothing more */
    CHECK(nm_input_update(&in, 0, 30) == 0);
    CHECK(nm_input_update(&in, NM_BTN_A, 40) == NM_BTN_A);                          /* again after a release */
    /* two buttons at once */
    nm_input_init(&in);
    CHECK(nm_input_update(&in, NM_BTN_A | NM_BTN_B, 0) == (NM_BTN_A | NM_BTN_B));
    CHECK(nm_input_update(&in, NM_BTN_A | NM_BTN_B | NM_BTN_X, 10) == NM_BTN_X);
    /* UP held: edge at 1000, then 1300, 1380, 1460 ... (10 ms frames) */
    nm_input_init(&in);
    for (t = 1000; t <= 1500; t += 10) {
        ev = nm_input_update(&in, NM_BTN_UP | NM_BTN_RIGHT, t);
        if (ev & NM_BTN_UP) {
            ups++;
            CHECK(t == 1000 || t == 1300 || t == 1380 || t == 1460);
        }
        if (ev & NM_BTN_RIGHT) rights++;
    }
    CHECK(ups == 4);
    CHECK(rights == 1);                                                              /* RIGHT does not repeat */
    CHECK(nm_input_held_ms(&in, NM_BTN_UP, 1500) == 500);
    nm_input_update(&in, 0, 1510);
    CHECK(nm_input_held_ms(&in, NM_BTN_UP, 1510) == 0);
    /* a slow frame rate does not fire a burst */
    nm_input_init(&in);
    nm_input_update(&in, NM_BTN_DOWN, 0);
    CHECK(nm_input_update(&in, NM_BTN_DOWN, 1000) == NM_BTN_DOWN);
    CHECK(nm_input_update(&in, NM_BTN_DOWN, 1010) == 0);
    /* a clock that wraps */
    nm_input_init(&in);
    nm_input_update(&in, NM_BTN_UP, 0xFFFFFF00u);
    CHECK(nm_input_update(&in, NM_BTN_UP, 0x100u) == NM_BTN_UP);                    /* 0x200 ms later */
}

/* ---- menu_host ui: the UI core on a virtual clock, driven by a script ---- */

static nm_ui_t ui;

/* the settings store (R277): one line; why= is the rest of the line */
static void store_line(void)
{
    const nm_store_t *st = &ui.store;
    printf("STORE mode=%d saves=%u writes=%u fails=%u creates=%u verify=%u slot=%d seq=%u lang=%d sort=%d nfav=%d last=%s why=%s\n", st->mode,
           (unsigned)st->saves, (unsigned)st->writes, (unsigned)st->fails, (unsigned)st->creates, (unsigned)st->verify_calls,
           st->slot, (unsigned)st->seq, (int)st->cur.lang, (int)st->cur.sort, st->cur.nfav,
           st->cur.last_folder[0] ? st->cur.last_folder : "-", st->why);
}

static void sim_summary(void)
{
    store_line();
    printf("SIM cmd_writes=%llu sector_writes=%llu begin=%d end=%d unsess=%d violations=%llu rcmds=%llu rsecs=%llu "
           "mounted=%d gdemu_mounts=%d named_mounts=%d mount_in_session=%d packets=%d endmode=%d endname=%s session=%d "
           "arm=%d disarm=%d info=%d dev1_refused=%d status=%d\n",
           (unsigned long long)sim_cmd_writes, (unsigned long long)sim_sector_writes, sim_begin_calls, sim_end_calls,
           sim_unsessioned_writes, (unsigned long long)sim_violations, (unsigned long long)sim_cmd_reads,
           (unsigned long long)sim_sector_reads, sim_mounted_number, sim_gdemu_mounts, sim_named_mounts, sim_mount_in_session, sim_packets, sim_end_mode,
           sim_end_name[0] ? sim_end_name : "-", sim_session, sim_arm_calls, sim_disarm_calls, sim_info_calls, sim_dev1_refused,
           sim_status_calls);
}

#define FRAME_MS 16

/* the box art's work (NETGD.ART or the disc's 0GDTEX.PVR): frames spent loading, the most card sectors read in one of them,
   and how long after the cursor stopped the picture came (ms, -1 = not yet) */
static int art_frames, art_maxrd, art_ms = -1;

static void frame(void)
{
    int before = ui.art.state;
    uint64_t rd = sim_sector_reads;
    nm_ui_step(&ui);
    if (before == NM_ART_LOADING || before == NM_ART_DISC || (before == NM_ART_WAIT && ui.art.state != NM_ART_WAIT &&
                                                                 ui.art.state != NM_ART_NONE)) {
        art_frames++;
        if ((int)(sim_sector_reads - rd) > art_maxrd) art_maxrd = (int)(sim_sector_reads - rd);
        if (getenv("NM_ART_TRACE")) printf("ARTFRAME rd=%d state=%d->%d phase=%d\n", (int)(sim_sector_reads - rd), before, ui.art.state, ui.art.gt.phase);
    }
    if (before != NM_ART_READY && ui.art.state == NM_ART_READY) art_ms = (int)(nm_plat_millis() - ui.art.since);
    if (ui.art.state == NM_ART_WAIT && before != NM_ART_WAIT) { art_frames = 0; art_ms = -1; }
    nm_plat_sleep(FRAME_MS);
}

static void run_ms(uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += FRAME_MS) frame();
}

static void dump_screen(void)
{
    char row[NM_COLS + 1];
    printf("SCREEN state=%d cursor=%d top=%d count=%d scan=%d\n", ui.state, ui.cursor, ui.top, ui.list.count, ui.scan.state);
    for (int r = 0; r < NM_ROWS; r++) {
        nm_screen_row_text(&nm_host_screen, r, row);
        printf("S%02d|%s\n", r, row);
    }
    printf("END\n");
    {
        uint8_t le[NM_ART_BYTES];
        uint32_t crc = 0;
        if (nm_host_art) {
            for (int i = 0; i < NM_ART_PW * NM_ART_PH; i++) { le[i * 2] = (uint8_t)nm_host_art[i]; le[i * 2 + 1] = (uint8_t)(nm_host_art[i] >> 8); }
            crc = ng_crc32(0, le, sizeof le);
        }
        printf("ART shown=%d crc=%08X dirty=%d layout=%d state=%d src=%d frames=%d maxrd=%d ms=%d\n", nm_host_art ? 1 : 0,
               (unsigned)crc, nm_host_art_dirty, ui.art_layout, ui.art.state, ui.art.src, art_frames, art_maxrd, art_ms);
    }
}

/* what nm_plat_exec prints of the UI (the Tools menu's start) */
static void exec_hook(void)
{
    printf("TOOL id=%d src=%d trace=%s state=%d\n", ui.tool_id, ui.tool_src, ui.tool_trace, ui.state);
}

static int pad_stuck;           /* B reads down whatever the script presses (a pad that reports it all the time) */
static uint32_t ui_stuck_bits;   /* stuckA, stuckS, stuckR */
static uint32_t ui_buttons(void) { return nm_host_buttons | ui_stuck_bits | (pad_stuck ? NM_BTN_B : 0); }

/* the scripted presses come from a healthy pad, except the buttons that are stuck */
static void prearm_pad(uint32_t stuck)
{
    if (!(stuck & NM_BTN_B)) ng_btnguard_prearm(&ui.bguard, 1);
    if (!(stuck & NM_BTN_A)) ng_btnguard_prearm(&ui.aguard, 1);
    ng_btnguard_prearm(&ui.sguard, 1);
}

static uint32_t button_by_name(const char *n)
{
    static const struct { const char *name; uint32_t bit; } tab[] = {
        { "U", NM_BTN_UP }, { "D", NM_BTN_DOWN }, { "L", NM_BTN_LEFT }, { "R", NM_BTN_RIGHT }, { "A", NM_BTN_A },
        { "B", NM_BTN_B }, { "X", NM_BTN_X }, { "Y", NM_BTN_Y }, { "S", NM_BTN_START }, { "LT", NM_BTN_LT }, { "RT", NM_BTN_RT },
    };
    for (unsigned i = 0; i < sizeof tab / sizeof tab[0]; i++) if (!strcmp(tab[i].name, n)) return tab[i].bit;
    return 0;
}

static void run_event(char *ev)
{
    uint32_t bit;
    if (!strcmp(ev, "dump")) { dump_screen(); return; }
    if (!strcmp(ev, "view")) { nm_host_view_dump(); return; }             /* the new look's texts (view_host.c) */
    if (!strncmp(ev, "shot:", 5)) { nm_host_shot(ev + 5); return; }      /* NM_SHOT_DIR/NAME.ppm of the last frame */
    if (!strcmp(ev, "step")) { frame(); return; }
    if (!strcmp(ev, "store")) { store_line(); return; }
    if (!strcmp(ev, "scan")) {
        for (int i = 0; i < 200000 && (ui.state == NM_S_BOOT || ui.scan.state == NM_SCAN_RUNNING || ui.scan.state == NM_SCAN_IDLE); i++) {
            frame();
            if (ui.state == NM_S_NOFW || ui.state == NM_S_NOSD) break;
        }
        return;
    }
    if (!strcmp(ev, "rflipall")) { sim_rflip_every = 1; return; }
    if (!strcmp(ev, "rflipboth")) { sim_rflip_every = 1; sim_rflipn_every = 1; return; }
    if (!strcmp(ev, "rflipoff")) { sim_rflip_every = 0; sim_rflipn_every = 0; return; }
    if (!strcmp(ev, "ua")) { sim_ua_mode = 1; sim_ua_pending = 1; return; }
    if (!strcmp(ev, "sdwtimeout")) { sim_sdw_timeout(); return; }              /* b4 ended the SD session by itself */
    if (!strcmp(ev, "sdwrefuse")) { sim_sdw_refuse = 1; return; }               /* from now on ARM is refused */
    if (!strcmp(ev, "nocontroller")) { nm_host_controller = 0; return; }
    if (!strcmp(ev, "controller")) { nm_host_controller = 1; return; }
    if (!strcmp(ev, "stuck")) { pad_stuck = 1; return; }
    if (!strcmp(ev, "unstuck")) { pad_stuck = 0; ui_stuck_bits = 0; return; }
    if (!strcmp(ev, "stuckA")) { ui_stuck_bits = NM_BTN_A; return; }
    if (!strcmp(ev, "stuckS")) { ui_stuck_bits = NM_BTN_START; return; }
    if (!strcmp(ev, "stuckR")) { ui_stuck_bits = NM_BTN_A | NM_BTN_B | NM_BTN_X | NM_BTN_Y | NM_BTN_START; return; }
    if (!strncmp(ev, "t:", 2)) { run_ms((uint32_t)atol(ev + 2)); return; }
    if (!strncmp(ev, "hold:", 5)) {
        char *colon = strchr(ev + 5, ':');
        if (!colon) return;
        *colon = 0;
        bit = button_by_name(ev + 5);
        nm_host_buttons = bit;
        run_ms((uint32_t)atol(colon + 1));
        nm_host_buttons = 0;
        frame();
        return;
    }
    bit = 0;                                    /* "A+X": several buttons in the same frame */
    for (char *part = ev; part;) {              /* not strtok: the caller is walking the script with it */
        char *plus = strchr(part, '+');
        uint32_t b;
        if (plus) *plus = 0;
        b = button_by_name(part);
        if (!b) { printf("unknown event '%s'\n", part); exit(2); }
        bit |= b;
        part = plus ? plus + 1 : NULL;
    }
    if (!bit) { printf("unknown event '%s'\n", ev); exit(2); }
    nm_host_buttons = bit;
    frame();
    nm_host_buttons = 0;
    frame();
}

/* menu_host ui <img> <sectors> --script "..." [--slots 2,3,5] [--ua] [--notready N] [--nofw] [--caps C] [--noimg] [--rflip K] [--rflip-all] */
static int ui_cmd(int argc, char **argv)
{
    const char *script = "";
    const char *img = argv[2];
    uint32_t sectors = (uint32_t)strtoul(argv[3], NULL, 10);
    int noimg = 0, k = 0, no_prearm = 0;
    char *copy, *tok;
    for (int i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "--script") && i + 1 < argc) script = argv[++i];
        else if (!strcmp(argv[i], "--slots") && i + 1 < argc) {
            char *s = argv[++i], *p;
            for (p = strtok(s, ","); p && k < 63; p = strtok(NULL, ",")) sim_slots[k++] = atoi(p);
        }
        else if (!strcmp(argv[i], "--ua")) { sim_ua_mode = 1; sim_ua_pending = 1; }
        else if (!strcmp(argv[i], "--notready") && i + 1 < argc) sim_notready_polls = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--nofw")) sim_fw_dead = 1;
        else if (!strcmp(argv[i], "--caps") && i + 1 < argc) sim_caps = (uint8_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--sdw-refuse")) sim_sdw_refuse = 1;
        else if (!strcmp(argv[i], "--failend") && i + 1 < argc) sim_fail_end = !strcmp(argv[++i], "stuck") ? 2 : 1;   /* R297: the DISARM */
        else if (!strcmp(argv[i], "--dev1-silent")) sim_dev1_silent = 1;
        else if (!strcmp(argv[i], "--fwlist") && i + 1 < argc) {      /* b4's positional 52 82: the firmware's folder order */
            char *s = argv[++i], *p;
            int m = 0;
            for (p = strtok(s, ","); p && m < 255; p = strtok(NULL, ",")) sim_fw_list[m++] = atoi(p);
        }
        else if (!strcmp(argv[i], "--noimg")) noimg = 1;
        else if (!strcmp(argv[i], "--rflip") && i + 1 < argc) sim_rflip_cmd = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--rflip-all")) sim_rflip_every = 1;
        else if (!strcmp(argv[i], "--nocontroller")) nm_host_controller = 0;
        else if (!strcmp(argv[i], "--console-lang") && i + 1 < argc) {        /* the console's language setting */
            const char *l = argv[++i];
            nm_host_console_lang = !strcmp(l, "ja") ? 1 : !strcmp(l, "en") ? 0 : -1;
        }
        else if (!strcmp(argv[i], "--no-prearm")) no_prearm = 1;
        else if (!strcmp(argv[i], "--b-stuck")) pad_stuck = 1;
        else if (!strcmp(argv[i], "--nobba")) nm_host_net_nodev = 1;
        else if (!strcmp(argv[i], "--noaddr") && i + 1 < argc) nm_host_net_noaddr = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--nolink") && i + 1 < argc) nm_host_net_nolink = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--stock")) sim_stock = 1;
        else if (!strcmp(argv[i], "--gdemu-version") && i + 1 < argc) sim_fw_version = (uint32_t)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--names") && i + 1 < argc) snprintf(sim_names, sizeof sim_names, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--builtin") && i + 1 < argc) {      /* ngmgr:N or dcload:N */
            const char *v = argv[++i];
            if (!strncmp(v, "ngmgr:", 6)) nm_host_builtin_size[NM_TOOL_NGMGR] = (uint32_t)strtoul(v + 6, NULL, 0);
            else if (!strncmp(v, "dcload:", 7)) nm_host_builtin_size[NM_TOOL_DCLOAD] = (uint32_t)strtoul(v + 7, NULL, 0);
        }
        else if (!strcmp(argv[i], "--nomem")) nm_host_alloc_fail = 1;
        else if (!strcmp(argv[i], "--exec-refuse")) nm_host_exec_refuse = 1;
        else if (!strcmp(argv[i], "--cut") && i + 1 < argc) sim_cut_after = atoll(argv[++i]);    /* power cut after N sector writes */
        else if (!strcmp(argv[i], "--wrefuse")) sim_wrefuse = 1;                                 /* every write command fails */
        else if (!strcmp(argv[i], "--ioerr") && i + 1 < argc) sim_ioerr_from = atoll(argv[++i]);  /* write N dropped, io_err */
    }
    if (!noimg && sim_open(img, sectors)) { printf("cannot open image\n"); return 2; }
    sim_trace = 1;
    sim_wtrace = 1;
    atexit(sim_summary);
    nm_ui_init(&ui);
    nm_host_exec_hook = exec_hook;
    nm_host_buttons_hook = ui_buttons;
    if (!no_prearm) prearm_pad(pad_stuck ? NM_BTN_B : 0);
    copy = malloc(strlen(script) + 1);
    strcpy(copy, script);
    for (tok = strtok(copy, " ,"); tok; tok = strtok(NULL, " ,")) {
        char ev[64];
        snprintf(ev, sizeof ev, "%s", tok);
        run_event(ev);
    }
    free(copy);
    return 0;
}

/* U12: a button counts only after a stable release from a present pad (ng_btnguard.h) */
static uint32_t g_feed(ng_btnguard_t *g, uint32_t pad, int down, int n, uint32_t t, uint32_t step, int *any)
{
    for (int i = 0; i < n; i++, t += step) if (ng_btnguard_update(g, pad, down, t)) *any = 1;
    return t;
}

static void u12_holdconfirm(void)
{
    ng_holdconfirm_t c;
    uint32_t t = 0;
    int ok = 0;
    /* down since before the question: never, however long */
    memset(&c, 0, sizeof c);
    for (int i = 0; i < 1000; i++, t += 16) ok |= ng_holdconfirm_update(&c, 1, 1, t, 1000);
    CHECK(!ok);
    /* released, then held: only after the full hold */
    for (int i = 0; i < 10; i++, t += 16) ok |= ng_holdconfirm_update(&c, 1, 0, t, 1000);
    CHECK(!ok);
    for (int i = 0; i < 62; i++, t += 16) ok |= ng_holdconfirm_update(&c, 1, 1, t, 1000);
    CHECK(!ok);
    t += 16;
    CHECK(ng_holdconfirm_update(&c, 1, 1, t, 1000));
    /* a pad change in the middle of a hold starts over, and the new pad must release first */
    t += 16;
    CHECK(!ng_holdconfirm_update(&c, 2, 1, t, 1000));
    CHECK(ng_holdconfirm_ms(&c, t) == 0);
    for (int i = 0; i < 100; i++, t += 16) ok |= ng_holdconfirm_update(&c, 2, 1, t, 1000);
    CHECK(!ok);
    /* no pad resets the hold */
    memset(&c, 0, sizeof c); t = 0;
    for (int i = 0; i < 10; i++, t += 16) ng_holdconfirm_update(&c, 1, 0, t, 1000);
    for (int i = 0; i < 40; i++, t += 16) ok |= ng_holdconfirm_update(&c, 1, 1, t, 1000);
    ok |= ng_holdconfirm_update(&c, 0, 0, t, 1000); t += 16;
    for (int i = 0; i < 40; i++, t += 16) ok |= ng_holdconfirm_update(&c, 1, 1, t, 1000);
    CHECK(!ok);
    /* a status no pad produces */
    CHECK(NM_PAD_IMPLAUSIBLE(0xFFFFu));
    CHECK(NM_PAD_IMPLAUSIBLE(NM_BTN_UP | NM_BTN_DOWN));
    CHECK(NM_PAD_IMPLAUSIBLE(NM_BTN_LEFT | NM_BTN_RIGHT));
    CHECK(NM_PAD_IMPLAUSIBLE(NM_BTN_A | NM_BTN_B | NM_BTN_X | NM_BTN_Y | NM_BTN_START));
    CHECK(!NM_PAD_IMPLAUSIBLE(NM_BTN_A | NM_BTN_B));
    CHECK(!NM_PAD_IMPLAUSIBLE(NM_BTN_UP | NM_BTN_RIGHT | NM_BTN_A));
    CHECK(!NM_PAD_IMPLAUSIBLE(0));
}

static void u12_btnguard(void)
{
    ng_btnguard_t g;
    uint32_t t;
    int any;
    /* an implausible status: never a release; an armed guard still sees B (a stop), an unarmed one does not */
    memset(&g, 0, sizeof g);
    for (t = 0; t < 400; t += 16) CHECK(!ng_btnguard_sample(&g, 1, 0, 1, t));
    CHECK(!g.armed);
    CHECK(!ng_btnguard_sample(&g, 1, 1, 1, t));
    CHECK(ng_btnguard_stuck(&g));
    ng_btnguard_prearm(&g, 1);
    CHECK(ng_btnguard_sample(&g, 1, 1, 1, t));
    /* polls inside one Maple frame are one sample: 4 quick ones and a late one are 2, not 5 */
    memset(&g, 0, sizeof g);
    for (t = 0; t < 4; t++) ng_btnguard_update(&g, 1, 0, t);
    ng_btnguard_update(&g, 1, 0, 130);
    CHECK(!g.armed);
    ng_btnguard_update(&g, 1, 0, 146);
    ng_btnguard_update(&g, 1, 0, 162);
    CHECK(g.armed);
    /* stuck from the first sample: never counts, and is reported */
    memset(&g, 0, sizeof g); any = 0;
    t = g_feed(&g, 1, 1, 1000, 0, 16, &any);
    CHECK(!any && ng_btnguard_stuck(&g));
    /* one up sample, and three up samples in one Maple frame, are not a release */
    g_feed(&g, 1, 0, 1, t, 16, &any); t += 16;
    t = g_feed(&g, 1, 1, 10, t, 16, &any);
    g_feed(&g, 1, 0, 50, t, 0, &any);           /* many polls of one status: no time has passed */
    t = g_feed(&g, 1, 1, 10, t, 16, &any);
    CHECK(!any && ng_btnguard_stuck(&g));
    /* a stable release arms it: the next press counts */
    t = g_feed(&g, 1, 0, 10, t, 16, &any);
    CHECK(!any && !ng_btnguard_stuck(&g));
    CHECK(ng_btnguard_update(&g, 1, 1, t));
    /* unplugged and back with B down: ignored again */
    t = g_feed(&g, 0, 0, 20, t, 16, &any); any = 0;
    t = g_feed(&g, 1, 1, 20, t, 16, &any);
    CHECK(!any && ng_btnguard_stuck(&g));
    /* no pad for a long time is not a release */
    memset(&g, 0, sizeof g); any = 0;
    t = g_feed(&g, 0, 0, 100, 0, 16, &any);
    t = g_feed(&g, 2, 1, 5, t, 16, &any);
    CHECK(!any && ng_btnguard_stuck(&g));
    /* a different pad starts over */
    memset(&g, 0, sizeof g); any = 0;
    t = g_feed(&g, 1, 0, 20, 0, 16, &any);
    CHECK(!ng_btnguard_update(&g, 7, 1, t));
    CHECK(ng_btnguard_stuck(&g));
    /* a healthy pad: not "stuck" before it arms, and the clock may wrap */
    memset(&g, 0, sizeof g); any = 0;
    t = g_feed(&g, 1, 0, 2, 0xFFFFFFF0u, 16, &any);
    CHECK(!ng_btnguard_stuck(&g));
    t = g_feed(&g, 1, 0, 10, t, 16, &any);
    CHECK(ng_btnguard_update(&g, 1, 1, t));
}

/* U8: the NGTP frame layer */
static void u8_frame(void)
{
    static uint8_t f[NGTP_MAX_FRAME + 16], big[NGTP_MAX_PAYLOAD + 1];
    uint8_t pay[40];
    ngtp_hdr_t h;
    size_t n;
    for (int i = 0; i < 40; i++) pay[i] = (uint8_t)(i * 5 + 1);
    /* a round trip */
    n = ngtp_frame_build(f, sizeof f, NGTP_LINE, NGTP_F_THROTTLED, 0x01020304u, pay, 40);
    CHECK(n == 16 + 40 + 4);
    CHECK(!memcmp(f, "NGT1", 4) && f[4] == NGTP_LINE && f[5] == 1 && f[6] == 0 && f[7] == 0);
    CHECK(f[8] == 4 && f[9] == 3 && f[10] == 2 && f[11] == 1);                       /* little endian sequence */
    CHECK(f[12] == 40 && f[13] == 0);
    CHECK(ngtp_hdr_parse(f, &h) == NGTP_OK && h.type == NGTP_LINE && h.flags == 1 && h.seq == 0x01020304u && h.len == 40);
    CHECK(ngtp_frame_check(f, f + 16, 40, f + 16 + 40) == NGTP_OK);
    /* the CRC is the zlib CRC-32 of header + payload: pin it with a known vector */
    {
        uint8_t e[20];
        size_t en = ngtp_frame_build(e, sizeof e, NGTP_PING, 0, 0, NULL, 0);
        CHECK(en == 20);
        CHECK(ngtp_frame_crc(e, NULL, 0) == ngtp_get32(e + 16));
    }
    /* a flipped bit anywhere in header or payload */
    for (int pos = 0; pos < 16 + 40; pos++) {
        uint8_t c[80];
        ngtp_hdr_t hh;
        memcpy(c, f, n);
        c[pos] ^= 0x04;
        if (ngtp_hdr_parse(c, &hh) == NGTP_OK && hh.len == 40) CHECK(ngtp_frame_check(c, c + 16, 40, c + 16 + 40) == NGTP_E_CRC);
    }
    {
        uint8_t c[80];
        memcpy(c, f, n);
        c[n - 1] ^= 0x80;                                                              /* in the CRC itself */
        CHECK(ngtp_frame_check(c, c + 16, 40, c + 16 + 40) == NGTP_E_CRC);
    }
    /* bad magic, bad zero field, too long */
    {
        uint8_t c[16];
        memcpy(c, f, 16);
        c[0] = 'X';
        CHECK(ngtp_hdr_parse(c, &h) == NGTP_E_MAGIC);
        memcpy(c, f, 16);
        c[6] = 1;
        CHECK(ngtp_hdr_parse(c, &h) == NGTP_E_MAGIC);
        memcpy(c, f, 16);
        ngtp_put32(c + 12, NGTP_MAX_PAYLOAD);
        CHECK(ngtp_hdr_parse(c, &h) == NGTP_OK && h.len == NGTP_MAX_PAYLOAD);
        ngtp_put32(c + 12, NGTP_MAX_PAYLOAD + 1);
        CHECK(ngtp_hdr_parse(c, &h) == NGTP_E_LENGTH);
        ngtp_put32(c + 12, 0xFFFFFFFFu);
        CHECK(ngtp_hdr_parse(c, &h) == NGTP_E_LENGTH);
    }
    /* sizes: the largest frame, and refusals */
    memset(big, 0x5A, sizeof big);
    CHECK(ngtp_frame_build(f, sizeof f, NGTP_DATA, 0, 1, big, NGTP_MAX_PAYLOAD) == NGTP_MAX_FRAME);
    CHECK(ngtp_frame_build(f, sizeof f, NGTP_DATA, 0, 1, big, NGTP_MAX_PAYLOAD + 1) == 0);
    CHECK(ngtp_frame_build(f, 19, NGTP_PING, 0, 1, NULL, 0) == 0);                    /* no room for the CRC */
    CHECK(ngtp_frame_build(f, 20, NGTP_PING, 0, 1, NULL, 0) == 20);
    /* building in place (the payload already at out+16) is allowed */
    memcpy(f + 16, pay, 40);
    CHECK(ngtp_frame_build(f, sizeof f, NGTP_LINE, 0, 7, f + 16, 40) == 60);
    CHECK(ngtp_frame_check(f, f + 16, 40, f + 56) == NGTP_OK && !memcmp(f + 16, pay, 40));
    /* the request types */
    for (int t = 0; t < 256; t++) CHECK(ngtp_is_request((uint8_t)t) == (t >= 1 && t <= 9));
    /* little-endian helpers */
    {
        uint8_t b[8];
        ngtp_put64(b, 0x0102030405060708ull);
        CHECK(b[0] == 8 && b[7] == 1 && ngtp_get64(b) == 0x0102030405060708ull);
    }
    /* the pass code is always four digits, and a seed maps the same way every time */
    for (uint32_t s = 0; s < 1000; s++) CHECK(nm_ui_code_from_seed(s) < 10000 && nm_ui_code_from_seed(s) == nm_ui_code_from_seed(s));
}

/* U10: the header of a box art file (step 11) */
static void u10_art(void)
{
    uint8_t h[16] = { 'N', 'G', 'A', 'R', 1, 0, 128, 0, 128, 0, 0, 0, 0, 0, 0, 0 };
    CHECK(nm_art_check_header(h) == 0);
    h[10] = 0xAA; h[15] = 0x55;
    CHECK(nm_art_check_header(h) == 0);                 /* the reserved bytes are not looked at */
    h[0] = 'X'; CHECK(nm_art_check_header(h) != 0); h[0] = 'N';
    h[3] = 'r'; CHECK(nm_art_check_header(h) != 0); h[3] = 'R';
    h[4] = 0; CHECK(nm_art_check_header(h) != 0);       /* version 0 */
    h[4] = 2; CHECK(nm_art_check_header(h) != 0);       /* version 2: a newer file than this menu knows */
    h[4] = 1; h[5] = 1; CHECK(nm_art_check_header(h) != 0); h[5] = 0;
    h[6] = 64; CHECK(nm_art_check_header(h) != 0); h[6] = 128;
    h[7] = 1; CHECK(nm_art_check_header(h) != 0); h[7] = 0;
    h[8] = 127; CHECK(nm_art_check_header(h) != 0); h[8] = 128;
    h[9] = 1; CHECK(nm_art_check_header(h) != 0); h[9] = 0;
    CHECK(nm_art_check_header(h) == 0);
    CHECK(NM_ART_COL + NM_ART_COLS == NM_COLS && NM_ART_COLS * 12 >= NM_ART_PW && NM_ART_ROWS * 24 >= NM_ART_PH);
}

/* U9: the discovery request and reply (step 9) */
static void u9_disc(void)
{
    char out[NM_DISC_MAX];
    size_t l;
    static const char ok[] = "NGTP-DISCOVER 1";
    CHECK(nm_disc_is_request(ok, sizeof ok - 1));
    CHECK(nm_disc_is_request("NGTP-DISCOVER 1\n", 16));
    CHECK(nm_disc_is_request("NGTP-DISCOVER 1 from=pc\r\n", 26));
    CHECK(!nm_disc_is_request("NGTP-DISCOVER 2", 15));
    CHECK(!nm_disc_is_request("NGTP-DISCOVER 10", 16));
    CHECK(!nm_disc_is_request("NGTP-DISCOVER", 13));
    CHECK(!nm_disc_is_request("NGTP-DISCOVEX 1", 15));
    CHECK(!nm_disc_is_request("ngtp-discover 1", 15));
    CHECK(!nm_disc_is_request("", 0));
    CHECK(!nm_disc_is_request("NGTP-HERE 1 name=NetGD", 22));            /* another Dreamcast's reply is not a request */
    l = nm_disc_reply(ok, sizeof ok - 1, 0, out, sizeof out);
    CHECK(l && l == strlen(out));
    CHECK_STR(out, "NGTP-HERE 1 name=NetGD app=" NM_VERSION " state=idle");
    l = nm_disc_reply(ok, sizeof ok - 1, 1, out, sizeof out);
    CHECK_STR(out, "NGTP-HERE 1 name=NetGD app=" NM_VERSION " state=busy");
    CHECK(nm_disc_reply("junk", 4, 0, out, sizeof out) == 0);
    CHECK(nm_disc_reply(ok, sizeof ok - 1, 0, out, 10) == 0);               /* too small: nothing half-written is sent */
}

/* ---- menu_host serve: the transfer screen on a real 127.0.0.1 socket, real time ---- */

static int serve_confirm;       /* 1 = A is held while the confirm screen shows, 2 = B */
static uint32_t serve_btn;
static uint32_t serve_stuck;    /* --pad-stuck A|AB: down all the time */
static int serve_zero;          /* --pad-stuck ZERO: an all-zero raw status (every button down) while the question is up */
static uint64_t confirm_t0;     /* when the question appeared: "allow" releases A first, then holds it */

static uint32_t serve_buttons(void)
{
    uint32_t stuck = serve_stuck | (pad_stuck ? NM_BTN_B : 0);
    if (ui.state == NM_S_NET_CONFIRM) {
        if (serve_zero) return 0x07FFu;
        if (!confirm_t0) confirm_t0 = nm_host_real_ms();
        if (serve_confirm == 3) return nm_host_real_ms() - confirm_t0 >= 300 ? 0x07FFu : stuck;
        if (serve_confirm == 1 && nm_host_real_ms() - confirm_t0 >= 300) return stuck | NM_BTN_A;
        return stuck | (serve_confirm == 2 ? NM_BTN_B : 0);
    }
    confirm_t0 = 0;
    return stuck | serve_btn;
}

/* menu_host serve <img> <sectors> --port P --code C [--cut N] [--idle-ms N] [--stopafter N] [--confirm allow|deny]
                   [--slots ..] [--ua] [--failend2] [--caps C] [--nobba] [--no-udp] [--timeout-ms T] [--dump] [--trace] */
static int serve_cmd(int argc, char **argv)
{
    const char *img = argv[2];
    uint32_t sectors = (uint32_t)strtoul(argv[3], NULL, 10), seed = 0, timeout_ms = 120000;
    unsigned code = 4821;
    int dump = 0, entered = 0, k = 0, tcpfix = 0, want = 0, depth = 0;
    uint32_t confirm_max = 0;
    uint64_t t0;
    for (int i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) nm_host_net_port = (uint16_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--code") && i + 1 < argc) code = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--cut") && i + 1 < argc) sim_cut_after = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--idle-ms") && i + 1 < argc) ui.idle_ms = (uint32_t)atol(argv[++i]);
        else if (!strcmp(argv[i], "--stopafter") && i + 1 < argc) nm_host_stop_after_polls = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--confirm") && i + 1 < argc) { i++; serve_confirm = !strcmp(argv[i], "allow") ? 1 : !strcmp(argv[i], "zero") ? 3 : 2; }
        else if (!strcmp(argv[i], "--ua")) { sim_ua_mode = 1; sim_ua_pending = 1; }
        else if (!strcmp(argv[i], "--failend2")) sim_fail_end2 = 1;
        else if (!strcmp(argv[i], "--failend") && i + 1 < argc) sim_fail_end = !strcmp(argv[++i], "stuck") ? 2 : 1;   /* b4: the DISARM */
        else if (!strcmp(argv[i], "--hold-b-ms") && i + 1 < argc) nm_host_b_hold_ms = (uint32_t)atol(argv[++i]);
        else if (!strcmp(argv[i], "--caps") && i + 1 < argc) sim_caps = (uint8_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--nobba")) nm_host_net_nodev = 1;
        else if (!strcmp(argv[i], "--no-udp")) nm_host_no_udp = 1;
        else if (!strcmp(argv[i], "--tcpfix")) tcpfix = 1;
        else if (!strcmp(argv[i], "--pad-stuck") && i + 1 < argc) {
            const char *v = argv[++i];
            if (!strcmp(v, "ZERO")) serve_zero = 1;
            else serve_stuck = NM_BTN_A | (!strcmp(v, "AB") ? NM_BTN_B : 0);
        }
        else if (!strcmp(argv[i], "--confirm-max-ms") && i + 1 < argc) confirm_max = (uint32_t)atol(argv[++i]);
        else if (!strcmp(argv[i], "--want") && i + 1 < argc) want = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--depth") && i + 1 < argc) depth = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--b-stuck")) pad_stuck = 1;
        else if (!strcmp(argv[i], "--timeout-ms") && i + 1 < argc) timeout_ms = (uint32_t)atol(argv[++i]);
        else if (!strcmp(argv[i], "--dump")) dump = 1;
        else if (!strcmp(argv[i], "--trace")) sim_trace = 1;
        else if (!strcmp(argv[i], "--slots") && i + 1 < argc) {
            char *p;
            for (p = strtok(argv[++i], ","); p && k < 63; p = strtok(NULL, ",")) sim_slots[k++] = atoi(p);
        }
    }
    if (sim_open(img, sectors)) { printf("cannot open image\n"); return 2; }
    sim_protect_lba = 2048;
    nm_host_realtime = 1;
    nm_host_buttons_hook = serve_buttons;
    while (nm_ui_code_from_seed(seed) != (uint16_t)code) seed++;
    nm_host_entropy = seed;
    atexit(sim_summary);
    {
        uint32_t keep_idle = ui.idle_ms;
        nm_ui_init(&ui);
        if (keep_idle) ui.idle_ms = keep_idle;
        if (tcpfix) nm_ui_set_tcpfix(&ui, 1);
        if (want) ui.want_bytes = (uint32_t)want;
        if (depth) ui.depth = depth;
        if (confirm_max) ui.confirm_max_ms = confirm_max;
        prearm_pad(serve_stuck | (pad_stuck ? NM_BTN_B : 0));
    }
    for (int i = 0; i < 2000 && ui.state != NM_S_LIST; i++) {
        frame();
        if (ui.state == NM_S_NOFW || ui.state == NM_S_NOSD) { printf("SERVE-END state=%d\n", ui.state); return 0; }
    }
    serve_btn = NM_BTN_Y;
    frame();
    serve_btn = 0;
    frame();
    if (ui.state != NM_S_NET_IDLE) { printf("SERVE-END state=%d (the transfer screen did not open)\n", ui.state); if (dump) dump_screen(); return 0; }
    printf("WINDOW want=%u depth=%d tcpfix=%d rcvbuf=%u\n", (unsigned)ui.srv.want_max, ui.srv.depth, ui.tcpfix,
           (unsigned)nm_net_rcvbuf);
    printf("LISTENING %u code %04u\n", (unsigned)nm_host_net_port, code);
    fflush(stdout);
    t0 = nm_host_real_ms();
    for (;;) {
        frame();
        if (ui.state == NM_S_NET_IDLE || ui.state == NM_S_NET_BUSY || ui.state == NM_S_NET_CONFIRM) entered = 1;
        else if (entered) break;
        if (sim_dead) { printf("POWERCUT\n"); fflush(stdout); return 0; }
        if (nm_host_real_ms() - t0 > timeout_ms) { printf("SERVE-TIMEOUT\n"); break; }
    }
    for (int i = 0; i < 100000 && (ui.state == NM_S_LIST) && ui.scan.state == NM_SCAN_RUNNING; i++) frame();
    printf("SERVE-END state=%d\n", ui.state);
    if (dump) dump_screen();
    return 0;
}

/* U11: the BBA bring-up steps (nm_netup.c) over fake KOS operations and a fake clock: order, time limits, error texts */
typedef struct {
    uint64_t now;
    int nifs;                   /* netifs eth_init gives */
    int drivers_calls, starts, devices, arps, logs;
    int done_after_ms;          /* net_init returns this long after the start (-1 = never) */
    int rc;                     /* ... with this result */
    uint64_t started_at;
    int have_dev;
    int arp_after_ms;           /* the PC answers the ARP this long after the first lookup (-1 = never) */
    uint64_t arp_t0;
    uint32_t ip_seen, gw_seen, mask_seen, bcast_seen, dev_ip;
    uint32_t arp_ip;
    int again;                  /* init_again: 1 = a second net_init is possible (0 = as KOS 2.3: it would abort) */
    int again_calls;
    char last[80];
} fake_net_t;

static uint64_t fk_now(void *c) { return ((fake_net_t *)c)->now; }
static void fk_sleep(void *c, uint32_t ms) { ((fake_net_t *)c)->now += ms; }
static int fk_drivers(void *c, uint32_t ip, uint32_t mask, uint32_t bcast, uint32_t gw)
{
    fake_net_t *f = (fake_net_t *)c;
    f->drivers_calls++;
    f->ip_seen = ip; f->mask_seen = mask; f->bcast_seen = bcast; f->gw_seen = gw;
    return f->nifs;
}
static int fk_start(void *c) { fake_net_t *f = (fake_net_t *)c; f->starts++; f->started_at = f->now; return 0; }
static int fk_done(void *c, int *rc)
{
    fake_net_t *f = (fake_net_t *)c;
    if (f->done_after_ms < 0 || f->now - f->started_at < (uint64_t)f->done_after_ms) return 0;
    *rc = f->rc;
    return 1;
}
static int fk_device(void *c, uint32_t ip, uint32_t mask, uint32_t bcast, uint32_t gw, const char **name)
{
    fake_net_t *f = (fake_net_t *)c;
    (void)mask; (void)bcast; (void)gw;
    f->devices++;
    if (!f->have_dev) return -1;
    f->dev_ip = ip;
    *name = "bba";
    return 0;
}
static int fk_arp(void *c, uint32_t pc)
{
    fake_net_t *f = (fake_net_t *)c;
    if (!f->arps++) f->arp_t0 = f->now;
    f->arp_ip = pc;
    return f->arp_after_ms >= 0 && f->now - f->arp_t0 >= (uint64_t)f->arp_after_ms ? 0 : -1;
}
static int fk_again(void *c) { fake_net_t *f = (fake_net_t *)c; f->again_calls++; return f->again; }
static void fk_log(void *c, const char *line) { fake_net_t *f = (fake_net_t *)c; f->logs++; snprintf(f->last, sizeof f->last, "%s", line); }

static void fake_reset(fake_net_t *f, nm_netup_ops_t *ops, nm_netup_t *st, nm_netup_cfg_t *cfg)
{
    memset(f, 0, sizeof *f);
    f->now = 1000;
    f->nifs = 1;
    f->done_after_ms = 1200;
    f->have_dev = 1;
    f->arp_after_ms = 300;
    ops->ctx = f; ops->now_ms = fk_now; ops->sleep_ms = fk_sleep; ops->drivers = fk_drivers; ops->init_start = fk_start;
    ops->init_done = fk_done; ops->device = fk_device; ops->arp = fk_arp; ops->log = fk_log; ops->init_again = fk_again;
    memset(st, 0, sizeof *st);
    memset(cfg, 0, sizeof *cfg);
    cfg->static_ip = 0xC0A80A02u;
}

static void u11_netup(void)
{
    fake_net_t f;
    nm_netup_ops_t ops;
    nm_netup_t st;
    nm_netup_cfg_t cfg;
    char s[16];
    uint32_t m, b, g, pc;

    nm_netup_ipstr(0xC0A80A02u, s, sizeof s);
    CHECK_STR(s, "192.168.10.2");
    nm_netup_addrs(0xC0A80A02u, 0, &m, &b, &g, &pc);
    CHECK(m == 0xffffff00u && b == 0xC0A80AFFu && g == 0xC0A80A01u && pc == 0xC0A80A01u);
    nm_netup_addrs(0x0A000005u, 0x0A000063u, &m, &b, &g, &pc);
    CHECK(b == 0x0A0000FFu && g == 0x0A000063u && pc == 0x0A000063u);

    /* the direct cable: static IP, net_init in 1.2 s, the PC answers ARP */
    fake_reset(&f, &ops, &st, &cfg);
    CHECK(nm_netup_run(&st, &cfg, &ops) == 0);
    CHECK(st.stage == NM_NETUP_UP && st.arp_ok && st.why[0] == 0);
    CHECK(f.ip_seen == 0xC0A80A02u && f.gw_seen == 0xC0A80A01u && f.mask_seen == 0xffffff00u && f.bcast_seen == 0xC0A80AFFu);
    CHECK(f.dev_ip == 0xC0A80A02u && f.arp_ip == 0xC0A80A01u && f.starts == 1);
    CHECK(f.logs >= 4);
    /* a later call: no second start */
    CHECK(nm_netup_run(&st, &cfg, &ops) == 0 && f.starts == 1 && f.drivers_calls == 1);

    /* dcload-ip: its own IP and the PC's */
    fake_reset(&f, &ops, &st, &cfg);
    cfg.dcload = 1; cfg.dcload_ip = 0xC0A80114u; cfg.dcload_pc = 0xC0A80164u;
    CHECK(nm_netup_run(&st, &cfg, &ops) == 0 && f.ip_seen == 0xC0A80114u && f.arp_ip == 0xC0A80164u && f.gw_seen == 0xC0A80164u);
    fake_reset(&f, &ops, &st, &cfg);
    cfg.dcload = 1;
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOADDR && f.drivers_calls == 0 && strstr(st.why, "No IP address"));

    /* no IP built in */
    fake_reset(&f, &ops, &st, &cfg);
    cfg.static_ip = 0;
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOADDR && st.stage == NM_NETUP_DEAD && f.drivers_calls == 0);

    /* no BBA: no netif; final (DEAD), a later call does nothing */
    fake_reset(&f, &ops, &st, &cfg);
    f.nifs = 0;
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NODEV && st.stage == NM_NETUP_DEAD && f.starts == 0);
    CHECK(!strcmp(st.why, "BBA not found"));
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NODEV && f.drivers_calls == 1);

    /* no link: net_init returns -1 (the BBA's 10 s link wait).  As KOS 2.3 (init_again 0: a second net_init would hit
       assert(bba_rx_thread == NULL)): final, and no later call ever starts net_init again */
    fake_reset(&f, &ops, &st, &cfg);
    f.done_after_ms = 10000; f.rc = -1;
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && st.stage == NM_NETUP_DEAD && f.again_calls == 1);
    CHECK_STR(st.why, NM_NETUP_MSG_FINAL);
    CHECK(strstr(st.why, "restart") != NULL && strlen(st.why) <= 51);
    CHECK(f.devices == 0 && f.arps == 0 && f.starts == 1);
    f.rc = 0; f.done_after_ms = 0;
    {
        uint64_t t0 = f.now;
        CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && f.starts == 1 && f.drivers_calls == 1 && f.now == t0);
        CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && f.starts == 1 && st.stage == NM_NETUP_DEAD);
    }
    /* ... the same with no init_again at all (NULL = never) */
    fake_reset(&f, &ops, &st, &cfg);
    ops.init_again = NULL;
    f.done_after_ms = 10000; f.rc = -1;
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && st.stage == NM_NETUP_DEAD);
    f.rc = 0;
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && f.starts == 1);
    /* a platform that can run net_init again (init_again 1): NEW, the retry text, and a retry can succeed */
    fake_reset(&f, &ops, &st, &cfg);
    f.again = 1;
    f.done_after_ms = 10000; f.rc = -1;
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && st.stage == NM_NETUP_NEW);
    CHECK_STR(st.why, NM_NETUP_MSG_RETRY);
    CHECK(strlen(st.why) <= 51);
    f.rc = 0;
    CHECK(nm_netup_run(&st, &cfg, &ops) == 0 && f.starts == 2 && st.stage == NM_NETUP_UP && st.why[0] == 0);

    /* net_init times out (WAITING), and then returns -1 while waited for again: final as well, still one start */
    fake_reset(&f, &ops, &st, &cfg);
    f.done_after_ms = -1; f.rc = -1;
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && st.stage == NM_NETUP_WAITING);
    f.done_after_ms = 0;
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && st.stage == NM_NETUP_DEAD && f.starts == 1);
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && f.starts == 1);

    /* net_init never returns: bounded by init_ms (default 30 s), WAITING; a retry never starts a second net_init */
    fake_reset(&f, &ops, &st, &cfg);
    f.done_after_ms = -1;
    {
        uint64_t t0 = f.now;
        CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && st.stage == NM_NETUP_WAITING);
        CHECK(f.now - t0 >= NM_NETUP_INIT_MS && f.now - t0 <= NM_NETUP_INIT_MS + NM_NETUP_POLL_MS);
        CHECK(strlen(st.why) <= 51);
        t0 = f.now;
        CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && f.starts == 1 && f.now - t0 <= NM_NETUP_INIT_MS + NM_NETUP_POLL_MS);
        CHECK(strstr(st.why, "restart") != NULL);
    }
    /* ... and when it does return later, the next call completes the bring-up */
    f.done_after_ms = 0;
    CHECK(nm_netup_run(&st, &cfg, &ops) == 0 && f.starts == 1 && st.stage == NM_NETUP_UP);

    /* a short init limit from the config */
    fake_reset(&f, &ops, &st, &cfg);
    f.done_after_ms = -1; cfg.init_ms = 2000;
    {
        uint64_t t0 = f.now;
        CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NOLINK && f.now - t0 <= 2000 + NM_NETUP_POLL_MS);
    }

    /* net_init ok but no default device */
    fake_reset(&f, &ops, &st, &cfg);
    f.have_dev = 0;
    CHECK(nm_netup_run(&st, &cfg, &ops) == NM_NET_NODEV && st.stage == NM_NETUP_DEAD && f.arps == 0);
    CHECK(strstr(st.why, "BBA not found") == st.why);

    /* the PC never answers the ARP: still up, bounded by arp_ms */
    fake_reset(&f, &ops, &st, &cfg);
    f.arp_after_ms = -1; cfg.arp_ms = 3000;
    {
        uint64_t t0;
        f.done_after_ms = 0;
        t0 = f.now;
        CHECK(nm_netup_run(&st, &cfg, &ops) == 0 && !st.arp_ok && st.stage == NM_NETUP_UP);
        CHECK(f.now - t0 >= 3000 && f.now - t0 <= 3000 + 100);
        CHECK(strstr(f.last, "no ARP answer") != NULL);
    }
}

/* U13 (R277): the settings file's slots: encode / decode round trip, every kind of damage, the slot choice */
static void u13_store(void)
{
    static nm_settings_t s, t;
    static uint8_t a[NM_SET_SLOT], file[NM_SET_SIZE];
    uint32_t seq = 0;
    int newer = 0;
    nm_settings_defaults(&s);
    s.lang = 2;
    snprintf(s.last_folder, sizeof s.last_folder, "0123");
    snprintf(s.last_disc, sizeof s.last_disc, "My Game (Disc 2)");
    s.nfav = 3;
    snprintf(s.fav[0], sizeof s.fav[0], "02"); snprintf(s.fav[1], sizeof s.fav[1], "MYGAME"); snprintf(s.fav[2], sizeof s.fav[2], "0150");
    CHECK(nm_settings_encode(&s, 7, a) == 0);
    CHECK(!memcmp(a, "NGMS", 4) && a[4] == 1 && a[5] == 0 && a[6] == 20 && a[8] == 7);
    CHECK(nm_settings_decode(a, &t, &seq) == NM_SLOT_OK && seq == 7);
    CHECK(t.lang == 2 && !strcmp(t.last_folder, "0123") && !strcmp(t.last_disc, "My Game (Disc 2)") && t.nfav == 3);
    CHECK(!strcmp(t.fav[1], "MYGAME") && t.extra_len == 0);
    /* every single bit flip of the header and payload is caught (CRC), and so is a byte in the zero tail */
    {
        uint32_t len = (uint32_t)a[12] | (uint32_t)a[13] << 8;
        int missed = 0;
        for (uint32_t i = 0; i < NM_SET_HDR + len + 8; i++) {
            nm_settings_t u;
            a[i] ^= 0x10;
            if (nm_settings_decode(a, &u, &seq) == NM_SLOT_OK) missed++;
            a[i] ^= 0x10;
        }
        CHECK(missed == 0);
        a[NM_SET_SLOT - 1] = 1;
        CHECK(nm_settings_decode(a, &t, &seq) == NM_SLOT_BAD);
        a[NM_SET_SLOT - 1] = 0;
    }
    memset(a, 0, sizeof a);
    CHECK(nm_settings_decode(a, &t, &seq) == NM_SLOT_BAD);                          /* an empty slot */
    memset(a, 0xFF, sizeof a);
    CHECK(nm_settings_decode(a, &t, &seq) == NM_SLOT_BAD);
    /* a name of NM_FOLDER_MAX characters round-trips */
    memset(s.last_folder, 'x', NM_FOLDER_MAX); s.last_folder[NM_FOLDER_MAX] = 0;
    CHECK(nm_settings_encode(&s, 1, a) == 0);
    CHECK(nm_settings_decode(a, &t, &seq) == NM_SLOT_OK && strlen(t.last_folder) == NM_FOLDER_MAX);
    /* 128 favourites of 30 characters fit in a slot (about 100 asked for); a longer list is refused, never cut */
    s.nfav = NM_SET_FAV_MAX;
    for (int i = 0; i < NM_SET_FAV_MAX; i++) { memset(s.fav[i], 'a' + i % 26, 25); snprintf(s.fav[i] + 25, 6, "%05d", i); }
    s.last_folder[0] = 0;
    CHECK(nm_settings_encode(&s, 1, a) == 0);
    CHECK(nm_settings_decode(a, &t, &seq) == NM_SLOT_OK && t.nfav == NM_SET_FAV_MAX && !strcmp(t.fav[127], s.fav[127]));
    for (int i = 0; i < NM_SET_FAV_MAX; i++) memset(s.fav[i], 'z', NM_FOLDER_MAX);
    CHECK(nm_settings_encode(&s, 1, a) == -1);
    /* a later stage's fields after the known ones are kept through a decode / encode */
    nm_settings_defaults(&s);
    snprintf(s.last_folder, sizeof s.last_folder, "05");
    s.extra_len = 3; s.extra[0] = 9; s.extra[1] = 8; s.extra[2] = 7;
    CHECK(nm_settings_encode(&s, 2, a) == 0);
    CHECK(nm_settings_decode(a, &t, &seq) == NM_SLOT_OK && t.extra_len == 3 && t.extra[2] == 7);
    /* the slot choice: the highest seq of the valid ones, serial (wraps) */
    memset(file, 0, sizeof file);
    CHECK(nm_settings_pick(file, &t, &seq, &newer) == -1 && !t.last_folder[0] && !newer);   /* none: defaults */
    nm_settings_defaults(&s);
    snprintf(s.last_folder, sizeof s.last_folder, "OLD"); nm_settings_encode(&s, 5, file);
    snprintf(s.last_folder, sizeof s.last_folder, "NEW"); nm_settings_encode(&s, 6, file + NM_SET_SLOT);
    CHECK(nm_settings_pick(file, &t, &seq, &newer) == 1 && !strcmp(t.last_folder, "NEW") && seq == 6);
    file[NM_SET_SLOT + 30] ^= 1;                                                    /* the newer torn: the older wins */
    CHECK(nm_settings_pick(file, &t, &seq, &newer) == 0 && !strcmp(t.last_folder, "OLD") && seq == 5);
    snprintf(s.last_folder, sizeof s.last_folder, "WRAP"); nm_settings_encode(&s, 0, file + NM_SET_SLOT);
    snprintf(s.last_folder, sizeof s.last_folder, "BEFORE"); nm_settings_encode(&s, 0xFFFFFFFFu, file);
    CHECK(nm_settings_pick(file, &t, &seq, &newer) == 1 && !strcmp(t.last_folder, "WRAP"));
    /* a later version: never written; its settings are not read, an older readable slot is */
    nm_settings_encode(&s, 9, file + NM_SET_SLOT);
    file[NM_SET_SLOT + 4] = 2;
    {
        uint32_t len = (uint32_t)file[NM_SET_SLOT + 12] | (uint32_t)file[NM_SET_SLOT + 13] << 8;
        uint32_t c = ng_crc32(ng_crc32(0, file + NM_SET_SLOT, 16), file + NM_SET_SLOT + NM_SET_HDR, len);
        for (int i = 0; i < 4; i++) file[NM_SET_SLOT + 16 + i] = (uint8_t)(c >> (8 * i));
    }
    CHECK(nm_settings_decode(file + NM_SET_SLOT, &t, &seq) == NM_SLOT_NEWER && seq == 9);
    CHECK(nm_settings_pick(file, &t, &seq, &newer) == 0 && newer && !strcmp(t.last_folder, "BEFORE"));
    /* review of R279: "NGMS" with an unknown header size is a later format too (whatever its CRC), and it blocks writes
       even when it is the older slot */
    file[NM_SET_SLOT + 4] = 1; file[NM_SET_SLOT + 6] = 24;
    CHECK(nm_settings_decode(file + NM_SET_SLOT, &t, &seq) == NM_SLOT_NEWER);
    file[NM_SET_SLOT + 8] = 0; file[NM_SET_SLOT + 9] = 0; file[NM_SET_SLOT + 10] = 0; file[NM_SET_SLOT + 11] = 0;
    CHECK(nm_settings_pick(file, &t, &seq, &newer) == 0 && newer);
    CHECK(nm_settings_fits(&s));
}

/* U14 (R279): the disc part of a title, and the grouping rules */
static void u14_discs(void)
{
    static const struct { const char *t, *base; int d, m; } ok[] = {
        { "Shenmue (Disc 1)", "Shenmue", 1, 0 }, { "Shenmue II [Disc 3]", "Shenmue II", 3, 0 },
        { "Skies of Arcadia (Disc 2 of 2)", "Skies of Arcadia", 2, 2 }, { "Grandia II (disc 1/3)", "Grandia II", 1, 3 },
        { "D2 Disc 4 of 4", "D2", 4, 4 }, { "Phantasy Star - Disc 2", "Phantasy Star", 2, 0 },
        { "Resident Evil CV (CD 2)", "Resident Evil CV", 2, 0 }, { "Lunar CD 1", "Lunar", 1, 0 },
        { "Lunar  -  CD-2  ", "Lunar", 2, 0 },
    };
    static const char *const no[] = { "Disc Jockey", "Shenmue Disc 1", "Disc 1", "CD", "Crazy Taxi 2", "Discworld",
                                      "Space Channel 5 (Disc 0)", "X (Disc 3 of 2)", "Abc (Disc 21)", "ABCD1", "Rez (Edition)",
                                      "PCD 2", "Game (Disc 1 of)" };
    char b[80];
    int d, m;
    for (unsigned i = 0; i < sizeof ok / sizeof ok[0]; i++) {
        int r = nm_order_disc(ok[i].t, b, sizeof b, &d, &m);
        if (!r || strcmp(b, ok[i].base) || d != ok[i].d || m != ok[i].m) { printf("FAIL disc '%s' -> %d '%s' %d %d\n", ok[i].t, r, b, d, m); bad++; }
    }
    for (unsigned i = 0; i < sizeof no / sizeof no[0]; i++)
        if (nm_order_disc(no[i], b, sizeof b, &d, &m)) { printf("FAIL disc '%s' taken (%s %d)\n", no[i], b, d); bad++; }
    {
        static nm_list_t l;
        static nm_order_t o;
        static nm_settings_t s;
        char t[96];
        nm_settings_defaults(&s);
        nm_list_init(&l);
        #define ADD(f, n, ti, st) do { int k_ = nm_list_add(&l, f, n); snprintf(l.items[k_].title, sizeof l.items[k_].title, "%s", ti); l.items[k_].state = st; } while (0)
        ADD("02", 2, "Shenmue (Disc 2)", NM_ST_COMPLETE);
        ADD("03", 3, "Crazy Taxi", NM_ST_COMPLETE);
        ADD("04", 4, "shenmue (disc 1)", NM_ST_COMPLETE);
        ADD("05", 5, "Shenmue (Disc 3)", NM_ST_COMPLETE);
        ADD("06", 6, "Grandia II (Disc 1)", NM_ST_COMPLETE);       /* disc 1 twice: not grouped */
        ADD("07", 7, "Grandia II (Disc 1)", NM_ST_COMPLETE);
        ADD("08", 8, "Lone (Disc 1)", NM_ST_COMPLETE);             /* alone: a single row */
        ADD("09", 9, "SKIES", NM_ST_COMPLETE);                     /* IP.BIN: GD-ROM1/2 and 2/2, product numbers of a set */
        ADD("10", 10, "SKIES", NM_ST_COMPLETE);
        ADD("11", 11, "D2 (Disc 1 of 4)", NM_ST_COMPLETE);         /* the counts disagree: not grouped */
        ADD("12", 12, "D2 (Disc 2 of 3)", NM_ST_COMPLETE);
        ADD("13", 13, "OTHER", NM_ST_COMPLETE);                    /* IP.BIN 1/2 and 2/2 but unrelated product numbers */
        ADD("14", 14, "OTHER", NM_ST_COMPLETE);
        l.items[7].disc = 1; l.items[7].discs = 2; snprintf(l.items[7].product, 11, "MK-51052");
        l.items[8].disc = 2; l.items[8].discs = 2; snprintf(l.items[8].product, 11, "MK-51053");
        l.items[11].disc = 1; l.items[11].discs = 2; snprintf(l.items[11].product, 11, "T-1201M");
        l.items[12].disc = 2; l.items[12].discs = 2; snprintf(l.items[12].product, 11, "HDR-0099");
        nm_order_build(&o, &l, NM_SORT_NUMBER, &s);
        CHECK(o.ngroups == 2 && o.count == 13 - 2 - 1);
        CHECK(o.group[0] >= 0 && o.grp[o.group[0]].n == 3 && o.item[0] == 2);                  /* row 0: Shenmue, disc 1 = 04 */
        CHECK(o.grp[o.group[0]].disc[0] == 1 && o.grp[o.group[0]].mem[2] == 3);
        nm_order_row_title(&o, &l, 0, t, sizeof t); CHECK_STR(t, "shenmue (3 discs)");
        CHECK(o.row[0] == 0 && o.row[2] == 0 && o.row[3] == 0 && o.row[1] == 1);
        CHECK(o.group[o.row[7]] >= 0 && o.row[7] == o.row[8]);                               /* SKIES by the IP.BIN */
        CHECK(o.group[o.row[4]] < 0 && o.group[o.row[5]] < 0 && o.row[4] != o.row[5]);
        CHECK(o.group[o.row[6]] < 0 && o.group[o.row[9]] < 0 && o.group[o.row[10]] < 0 && o.group[o.row[11]] < 0 && o.row[11] != o.row[12]);
        /* a favourite on any member pins the whole group; name order uses the base title */
        nm_fav_toggle(&s, "05");
        nm_order_build(&o, &l, NM_SORT_NAME, &s);
        CHECK(o.pinned == 1 && o.group[0] >= 0 && o.fav[0] && o.item[0] == 2);
        nm_order_row_title(&o, &l, 1, t, sizeof t); CHECK_STR(t, "Crazy Taxi");
        nm_order_build2(&o, &l, NM_SORT_NUMBER, &s, 0);
        CHECK(o.ngroups == 0 && o.count == 13 && o.item[0] == 3);                              /* 05 pinned alone */
        #undef ADD
    }
}

static int selftest(void)
{
    u13_store();
    u14_discs();
    u1_slot();
    u2_ini();
    u3_titles();
    u4_ipbin();
    u5_text();
    u6_list();
    u7_input();
    u8_frame();
    u9_disc();
    u10_art();
    u11_netup();
    u12_btnguard();
    u12_holdconfirm();
    printf(bad ? "SELFTEST FAIL (%d)\n" : "SELFTEST OK\n", bad);
    return bad ? 1 : 0;
}

/* R240: nm_fw_position for every root folder (the property test against the firmware's own rules, run_tests.py
   TestFwPosProperty): one line per directory, in FatFs directory order:
     P <8.3 name>|<name as listed (fname)>|<number from the listed name>|<NM_FWPOS_* result>|<position> */
static int fwpos_cmd(int argc, char **argv)
{
    static char sname[512][13], lname[512][256];
    char why[96];
    int n = 0;
    DIR d;
    FILINFO fi;
    (void)argc;
    if (sim_open(argv[2], (uint32_t)strtoul(argv[3], NULL, 10))) { printf("cannot open image\n"); return 2; }
    if (ngdev_init() != 0 || ngfs_mount_light(why, sizeof why) != NG_OK) { printf("mount: %s\n", why); return 2; }
    if (f_opendir(&d, "0:/") != FR_OK) return 2;
    for (;;) {
        fi.fname[0] = 0;
        if (f_readdir(&d, &fi) != FR_OK) return 2;
        if (!fi.fname[0]) break;
        if (!(fi.fattrib & AM_DIR) || n == 512) continue;
        snprintf(sname[n], sizeof sname[n], "%s", fi.altname[0] ? fi.altname : fi.fname);
        snprintf(lname[n], sizeof lname[n], "%s", fi.fname);
        n++;
    }
    f_closedir(&d);
    for (int i = 0; i < n; i++) {
        unsigned num = nm_slot_number(lname[i]), pos = 0;
        int r = nm_fw_position(num, lname[i], &pos);
        printf("P %s|%s|%u|%d|%u\n", sname[i], lname[i], num, r, r == NM_FWPOS_OK ? pos : 0);
    }
    ngfs_unmount();
    return sim_dev1_refused ? 3 : 0;
}

/* R297: the pure parts of the direct start (nm_region.h), for run_tests.py TestRegionPure.
     rgn ip <file> [offset]          area, product, boot file of the IP.BIN header at offset (default 0)
     rgn dir <file> <name> [offset]  the directory record of <name> in the 2048-byte sector at offset
     rgn pvd <file> <fs_lba> [offset] the root directory of the PVD sector at offset
     rgn toc <first> <last> <entry1> ...  the high-density area's first FAD (words in hex)
     rgn direct <console> <area> / rgn len <size> */
static long rgn_read(const char *path, long off, uint8_t *buf, size_t n)
{
    FILE *f = fopen(path, "rb");
    long got;
    if (!f) return -1;
    if (fseek(f, off, SEEK_SET)) { fclose(f); return -1; }
    got = (long)fread(buf, 1, n, f);
    fclose(f);
    return got;
}

static int rgn_cmd(int argc, char **argv)
{
    static uint8_t buf[2048];
    const char *w = argv[2];
    if (!strcmp(w, "ip") && argc >= 4) {
        char prod[16], boot[20], let[4];
        long n = rgn_read(argv[3], argc >= 5 ? strtol(argv[4], NULL, 0) : 0, buf, sizeof buf);
        unsigned a;
        if (n < 0) return 2;
        a = nm_region_area(buf, (size_t)n);
        nm_region_letters(a, let, sizeof let);
        nm_region_product(buf, (size_t)n, prod, sizeof prod);
        printf("IP area=%u letters=%s product=%s boot=%d:%s\n", a, let, prod,
               nm_region_bootname(buf, (size_t)n, boot, sizeof boot), boot);
        return 0;
    }
    if (!strcmp(w, "dir") && argc >= 5) {
        uint32_t ext = 0, size = 0;
        int r;
        memset(buf, 0, sizeof buf);
        if (rgn_read(argv[3], argc >= 6 ? strtol(argv[5], NULL, 0) : 0, buf, sizeof buf) < 0) return 2;
        r = nm_region_dir_find(buf, argv[4], &ext, &size);
        printf("DIR found=%d ext=%u size=%u\n", r, (unsigned)ext, (unsigned)size);
        return 0;
    }
    if (!strcmp(w, "pvd") && argc >= 5) {
        uint32_t lba = 0, secs = 0, rel = 0;
        int r;
        memset(buf, 0, sizeof buf);
        if (rgn_read(argv[3], argc >= 6 ? strtol(argv[5], NULL, 0) : 0, buf, sizeof buf) < 0) return 2;
        r = nm_region_pvd_root(buf, (uint32_t)strtoul(argv[4], NULL, 0), &lba, &secs, &rel);
        printf("PVD r=%d root=%u secs=%u rel=%u\n", r, (unsigned)lba, (unsigned)secs, (unsigned)rel);
        return 0;
    }
    if (!strcmp(w, "toc") && argc >= 5) {
        uint32_t e[99];
        memset(e, 0xFF, sizeof e);
        for (int i = 5; i < argc && i - 5 < 99; i++) e[i - 5] = (uint32_t)strtoul(argv[i], NULL, 16);
        printf("TOC fad=%u\n", (unsigned)nm_region_hd_fad(e, (uint32_t)strtoul(argv[3], NULL, 16),
                                                          (uint32_t)strtoul(argv[4], NULL, 16)));
        return 0;
    }
    if (!strcmp(w, "direct") && argc >= 5) {
        printf("DIRECT %d\n", nm_region_direct((unsigned)strtoul(argv[3], NULL, 0), (unsigned)strtoul(argv[4], NULL, 0)));
        return 0;
    }
    if (!strcmp(w, "patch") && argc >= 6) {         /* rgn patch <in 32 KiB> <out> <console 1|2|4> */
        static uint8_t ipb[NM_IP_SIZE];
        FILE *f;
        int r;
        memset(ipb, 0, sizeof ipb);
        if (rgn_read(argv[3], 0, ipb, sizeof ipb) < 0) return 2;
        r = nm_region_patch_ip(ipb, sizeof ipb, (unsigned)strtoul(argv[5], NULL, 0));
        if (!(f = fopen(argv[4], "wb"))) return 2;
        fwrite(ipb, 1, sizeof ipb, f);
        fclose(f);
        printf("PATCH %d\n", r);
        return 0;
    }
    if (!strcmp(w, "len") && argc >= 4) {
        printf("LEN %u\n", (unsigned)nm_region_exec_len((uint32_t)strtoul(argv[3], NULL, 0)));
        return 0;
    }
    return 2;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && !strcmp(argv[1], "rgn")) return rgn_cmd(argc, argv);
    if (argc >= 2 && !strcmp(argv[1], "selftest")) return selftest();
    if (argc >= 4 && !strcmp(argv[1], "ui")) return ui_cmd(argc, argv);
    if (argc >= 4 && !strcmp(argv[1], "serve")) return serve_cmd(argc, argv);
    if (argc >= 4 && !strcmp(argv[1], "fwpos")) return fwpos_cmd(argc, argv);
    if (argc >= 3 && !strcmp(argv[1], "gdtex")) return gdtex_cmd(argc, argv);         /* test/gdtex_host.c */
    if (argc >= 5 && !strcmp(argv[1], "gtfuzz")) return gtfuzz_cmd(argc, argv);
    if (argc >= 4 && !strcmp(argv[1], "pvrfuzz")) return pvrfuzz_cmd(argc, argv);
    fprintf(stderr, "usage: menu_host selftest | ui <img> <sectors> --script \"<events>\" [options]\n");
    return 2;
}
