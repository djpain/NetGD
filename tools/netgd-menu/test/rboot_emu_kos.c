/* R297: an emulator check of the direct start (rboot_kos.c), without NetGD and without the menu.  make rbtest -> rbtest.elf
   (and rbtest.bin, the raw boot file).  test/rboot_emu_gdi.py puts rbtest.bin as 1ST_READ.BIN on a GD-ROM image (GDI) with
   an IP.BIN the user supplies (taken from their own disc), so that the emulator's BIOS boots it:

     stage 1 (booted by the BIOS): reads the IP.BIN of the disc in the drive (the same disc) and calls nm_plat_region_boot,
             exactly as the menu does after `52 82`: drive init, HD TOC, IP.BIN, ISO9660, the boot file (itself), the header to
             0x8C008000, arch_exec_at to the IP.BIN's bootstrap 1 (0x8C00B800, NM_IP_BOOT_OFF).
     stage 2 (started by the IP.BIN's bootstrap, i.e. by the direct start): says so.
   A word at 0x8CC00000 (uncached) tells the stages apart; stage 2 clears it.  Both write to the screen (BIOS font) and the
   debug console.  Not part of the menu; never run on hardware.

   The second use (the disc swap, as after `52 82`): booted from a CD (make rbtest-cdi: rbtest.cdi), stage 1 waits until a
   GD-ROM is in the drive (an emulator that swaps the disc while it runs, e.g. a game of another region) and starts that disc
   directly; the game then runs instead of stage 2. */
#include <stdio.h>
#include <string.h>
#include <kos.h>
#include <dc/biosfont.h>
#include <dc/video.h>
#include <dc/cdrom.h>
#include "nm_plat.h"
#include "nm_region.h"

#define MARK   ((volatile uint32_t *)0xACC00000u)
#define MAGIC  0x52425431u              /* "RBT1" */
#ifndef RBT_WAIT_MS
#define RBT_WAIT_MS 2000                /* stage 1 shows its lines this long before the start (a screenshot) */
#endif

KOS_INIT_FLAGS(INIT_DEFAULT & ~INIT_CDROM);

static void say(int row, const char *s)
{
    bfont_draw_str(vram_s + (40 + row * 30) * 640 + 20, 640, 1, s);
    printf("RBTEST %s\n", s);
}

int main(int argc, char **argv)
{
    static uint8_t ip[2048] __attribute__((aligned(32)));
    static cd_toc_t toc;
    char line[96];
    uint32_t fad;
    int r;
    (void)argc; (void)argv;
    vid_set_mode(DM_640x480, PM_RGB565);
    vid_clear(0, 0, 64);
    if (MARK[0] == MAGIC) {
        MARK[0] = 0;
        say(0, "stage 2: started by the direct start (IP.BIN bootstrap)");
        snprintf(line, sizeof line, "header at 8C008000: %.16s", (const char *)0xAC008000);
        say(1, line);
        snprintf(line, sizeof line, "product %.10s  area %.8s", (const char *)0xAC008040, (const char *)0xAC008030);
        say(2, line);
        for (;;) thd_sleep(1000);
    }
    say(0, "stage 1: booted by the BIOS");
    cdrom_init();
    for (int t = 0;; t++) {             /* a GD-ROM in the drive (at once for the GDI; after the swap for rbtest.cdi) */
        int st = 0, ty = 0;
        cdrom_reinit();
        if (cdrom_get_status(&st, &ty) == ERR_OK && ty == CD_GDROM) break;
        if (t == 0) say(1, "stage 1: waiting for a GD-ROM in the drive");
        thd_sleep(250);
    }
    if (cdrom_read_toc(&toc, true) != ERR_OK || !(fad = nm_region_hd_fad(toc.entry, toc.first, toc.last)) ||
        cdrom_read_sectors(ip, fad, 1) != ERR_OK) {
        say(1, "stage 1: cannot read the IP.BIN");
        for (;;) thd_sleep(1000);
    }
    snprintf(line, sizeof line, "IP.BIN at FAD %u, area bits %u", (unsigned)fad, nm_region_area(ip, sizeof ip));
    say(2, line);
    MARK[0] = MAGIC;
    thd_sleep(RBT_WAIT_MS);
    r = nm_plat_region_boot(ip);
    MARK[0] = 0;
    snprintf(line, sizeof line, "stage 1: the direct start gave up: %d", r);
    say(3, line);
    for (;;) thd_sleep(1000);
    return 0;
}
