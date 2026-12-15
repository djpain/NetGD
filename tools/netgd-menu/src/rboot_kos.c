/* KOS side of the direct start of another region's disc (nm_region.h, LOG R297): the console's region and the start itself.
   Kept out of plat_kos.c (netgd-t2 links that and never starts a disc).  Compile-checked with DreamSDK (KOS 2.3, 9ba0350f).
   NOT run on hardware.

   Written for this project from the KOS sources it calls and the public description of the boot (IP.BIN loaded to 0x8C008000,
   the boot file to 0x8C010000, the entry 0x8C008300: mc.pp.se/dc/ip.bin.html).  No code from other loaders.

   The steps, after `52 82` has mounted the disc:
     1. cdrom_init (the menu starts without INIT_CDROM; the G1 bus protection is already lifted, main_kos.c), cdrom_reinit:
        the BIOS GD-ROM calls, as any KOS program reading a disc.  A GD-ROM is required (CD_GDROM).
     2. The high-density TOC (GETTOC2, area 1): its first track must be data; IP.BIN = its first 16 sectors.  The first 256
        bytes must equal what the menu read from the card before the mount (the same disc, the same area symbols).
     3. ISO9660 on that track: the PVD at +16, the root directory, the boot file named at IP.BIN 0x60 (extents are disc LBAs,
        read at FAD = LBA + 150).  Read whole into one buffer after IP.BIN's bytes 0x300..0x7FFF.
     3b. The RAM copy of IP.BIN gets the console's area symbol and area text (nm_region_patch_ip; the disc is not changed).
     4. IP.BIN's bytes below the entry (NM_IP_BOOT_OFF, 0x3800) are written to 0xAC008000 (uncached, after a flush of those cache lines: arch_exec's
        trampoline invalidates the operand cache without writing it back).
     5. cdrom_shutdown, then arch_exec_at(buffer, len, 0xAC00B800): KOS shuts down (IRQs, maple, PVR, video, sound, timers),
        puts back the boot ROM's SR / VBR / FPSCR / stack, copies the buffer forward to 0x8C00B800 (IP.BIN's bootstrap 1, then
        the boot file at 0x8C010000) and jumps to bootstrap 1, which starts the game.  The license screen code at 0x8C008300
        (the ROM's entry) is not used: entered from here it went back to the BIOS in the emulator (nm_region.h).
   Any failure before 5 returns (nothing started) after cdrom_shutdown; the menu then hands off to the BIOS as it did before
   this existed.

   What arch_exec_at leaves behind (KOS 9ba0350f, checked for the CD audio review): spu_shutdown stops the AICA's ARM, resets
   the 64 channels (0x2800, channel words 0 and 20) and clears sound RAM, but does not write the CD input's level / pan
   (0x2040 / 0x2044: KOS's spu_cdda_init set them at start, non-zero); g2_dma_shutdown leaves the G2 DMA system-memory
   protection at 0x46597F00 (KOS's "enabled" value; what the boot ROM leaves is not known here: a game whose sound library
   does not set it itself may fail its AICA DMA - a hardware test item).  0x8C000000..0x8C007FFF (the BIOS's system area and
   vectors) is never written; 0x8C008000.. is IP.BIN's place, as at a BIOS boot.  The menu's SD write session is over before
   this (nm_ui.c direct_sd_idle). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <malloc.h>
#include <kos.h>
#include <arch/exec.h>
#include <arch/cache.h>
#include <dc/cdrom.h>
#include <dc/flashrom.h>
#include "nm_plat.h"
#include "nm_region.h"

#define IP_P2       0xAC008000u
#define BOOT_P2     (0xAC008000u + NM_IP_BOOT_OFF)
#define BOOT_P1     (0x8C008000u + NM_IP_BOOT_OFF)
#define STACK_GAP   (32u * 1024u)       /* as tools_kos.c: the trampoline buffer and arch_exec's frames lie below our frame */
#define READ_CHUNK  32u                 /* sectors per read command */
#ifndef NM_RB_NO_PATCH
#define NM_RB_NO_PATCH 0                /* 1: no region patch of the RAM copy (an emulator experiment, R297) */
#endif

unsigned nm_plat_console_region(void)
{
    int r = flashrom_get_region();
    return r == FLASHROM_REGION_JAPAN ? NM_AREA_J : r == FLASHROM_REGION_US ? NM_AREA_U :
           r == FLASHROM_REGION_EUROPE ? NM_AREA_E : 0;
}

static uint32_t p1(const void *p) { return ((uint32_t)(uintptr_t)p & 0x1FFFFFFFu) | 0x80000000u; }

/* n sectors from FAD fad; a failed read is tried twice more */
static int rd(void *buf, uint32_t fad, uint32_t n)
{
    for (int t = 0; t < 3; t++)
        if (cdrom_read_sectors(buf, fad, n) == ERR_OK) return 0;
    return -1;
}

/* every failure comes after cdrom_init: take KOS's GD-ROM vblank handler and G1 DMA event handlers out again before the BIOS
   hand-off that follows (arch_menu does not shut KOS down) (R312).  Not everything goes back: cdrom_shutdown does not undo
   cdrom_init's syscall_gdrom_init nor its G1 DMA memory unlock (the BIOS initialises the drive again).  KOS 9ba0350f:
   cdrom_init sets its `inited` before its own cdrom_reinit, so this also covers a step-1 failure; a no-op when nothing was
   set up. */
static int fail(int code, uint8_t *a, uint8_t *b)
{
    printf("netgd-menu: direct start gave up (step %d)\n", code);
    free(a);
    free(b);
    cdrom_shutdown();
    return -code;
}

int nm_plat_region_boot(const uint8_t *want)
{
    static cd_toc_t toc;
    static uint8_t sec[2048] __attribute__((aligned(32)));
    volatile uint8_t here = 0;          /* on this thread's stack: the trampoline is built just below */
    uint8_t *ipb = NULL, *img = NULL;
    char name[20];
    uint32_t fad, fs_lba, root_lba, root_secs, rel, ext = 0, size = 0, len, nsec, top;
    int status = 0, type = 0, found = 0;

    printf("netgd-menu: direct start\n");
    cdrom_init();                       /* no-op when it already ran; it ends with cdrom_reinit */
    if (cdrom_reinit() != ERR_OK) return fail(NM_RB_E_INIT, ipb, img);
    if (cdrom_get_status(&status, &type) != ERR_OK || type != CD_GDROM) return fail(NM_RB_E_TYPE, ipb, img);
    if (cdrom_read_toc(&toc, true) != ERR_OK) return fail(NM_RB_E_TOC, ipb, img);
    fad = nm_region_hd_fad(toc.entry, toc.first, toc.last);
    if (fad < 150) return fail(NM_RB_E_TOC, ipb, img);
    fs_lba = fad - 150;

    ipb = memalign(32, NM_IP_SIZE);
    if (!ipb) return fail(NM_RB_E_MEM, ipb, img);
    if (rd(ipb, fad, NM_IP_SECTORS)) return fail(NM_RB_E_IPREAD, ipb, img);
    if (memcmp(ipb, want, 256) || !nm_region_area(ipb, NM_IP_SIZE)) return fail(NM_RB_E_IPDIFF, ipb, img);
    if (!nm_region_bootname(ipb, NM_IP_SIZE, name, sizeof name)) return fail(NM_RB_E_IPDIFF, ipb, img);
    /* the RAM copy says this console's region too (nm_region_patch_ip); the disc is not changed */
#if !NM_RB_NO_PATCH
    nm_region_patch_ip(ipb, NM_IP_SIZE, nm_plat_console_region());
#endif

    if (rd(sec, fad + 16, 1) || nm_region_pvd_root(sec, fs_lba, &root_lba, &root_secs, &rel))
        return fail(NM_RB_E_PVD, ipb, img);
    for (uint32_t i = 0; i < root_secs && !found; i++) {
        if (rd(sec, root_lba + i + 150, 1)) return fail(NM_RB_E_PVD, ipb, img);
        found = nm_region_dir_find(sec, name, &ext, &size);
    }
    if (!found) return fail(NM_RB_E_NOFILE, ipb, img);
    len = nm_region_exec_len(size);
    if (!len || (uint64_t)ext + rel + 150 + size / 2048 > 0xFFFFFFu) return fail(NM_RB_E_SIZE, ipb, img);
    ext += rel;
    nsec = (size + 2047) / 2048;
    printf("netgd-menu: %s at LBA %u, %u bytes\n", name, (unsigned)ext, (unsigned)size);

    img = memalign(32, (NM_IP_SIZE - NM_IP_BOOT_OFF) + nsec * 2048u);
    if (!img) return fail(NM_RB_E_MEM, ipb, img);
    memcpy(img, ipb + NM_IP_BOOT_OFF, NM_IP_SIZE - NM_IP_BOOT_OFF);
    for (uint32_t done = 0; done < nsec; ) {
        uint32_t n = nsec - done < READ_CHUNK ? nsec - done : READ_CHUNK;
        if (rd(img + (NM_IP_SIZE - NM_IP_BOOT_OFF) + done * 2048u, ext + 150 + done, n)) return fail(NM_RB_E_READ, ipb, img);
        done += n;
    }

    /* the forward copy to 0x8C008000 + NM_IP_BOOT_OFF must not overwrite its own source ahead of it, nor reach the trampoline on this stack */
    top = p1((const void *)&here);
    if (p1(img) < BOOT_P1 || top < BOOT_P1 + len + STACK_GAP) return fail(NM_RB_E_ROOM, ipb, img);

    /* IP.BIN's header (0x000..0x2FF): written uncached, after any cache line of it is written back and dropped */
    dcache_flush_range(0x8C008000u, NM_IP_BOOT_OFF);
    for (uint32_t i = 0; i < NM_IP_BOOT_OFF; i += 4) {
        uint32_t w;
        memcpy(&w, ipb + i, 4);
        *(volatile uint32_t *)(IP_P2 + i) = w;
    }
    cdrom_shutdown();
    printf("netgd-menu: arch_exec_at %u bytes from %08X to %08X\n", (unsigned)len, (unsigned)p1(img), (unsigned)BOOT_P2);
    arch_exec_at(img, len, BOOT_P2);    /* does not return */
}
