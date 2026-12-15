/* Starting a disc of another region (LOG R297).  Pure logic: the KOS side is rboot_kos.c, the host tests use it directly.

   Why: the stock BIOS boots a disc only when the IP.BIN's area symbols (bytes 0x30.., 'J' 'U' 'E' at positions 0, 1, 2) include
   the console's region; otherwise it stays in its menu (LOG R295: ChuChu Rocket, area " U", on a Japanese console).  The
   menu's normal hand-off restarts the console (arch_reboot) or calls the BIOS menu, so the BIOS makes that check.

   What the menu does instead, for such a disc only (nm_region_direct): after `52 82` mounted it, it loads the disc itself as
   the boot ROM would - the IP.BIN (16 sectors at the start of the high-density area's first track) to 0x8C008000, the boot
   file named in it (ISO9660 root, absolute LBAs: ChuChu Rocket's lies in its last data track, track 19) to 0x8C010000 - and
   runs the IP.BIN's own bootstrap 1 at 0x8C00B800 (the game's start, after where the SEGA license screen code would run;
   NM_IP_BOOT_OFF below).  The BIOS checks the area symbols
   (0x30) and the area texts (0x3700 slots) before that; the menu does not go through that check.  The disc is never changed;
   only the RAM copy of the IP.BIN gets the console's area symbol and text too (nm_region_patch_ip), for a bootstrap or game
   that reads them.  GD-ROM only (a CD's boot file is scrambled): anything else keeps the BIOS hand-off.  Written for this
   project from public descriptions of the boot (mc.pp.se/dc/ip.bin.html) and the KOS sources it calls; the area texts are
   KallistiOS makeip's (BSD 2-Clause).

   The console's region: KOS flashrom_get_region() (the flash ROM's system partition, "00000" Japan, "00110" USA, "00211"
   Europe).  Unknown or unreadable: never the direct start (the BIOS hand-off as before). */
#ifndef NM_REGION_H
#define NM_REGION_H
#include <stddef.h>
#include <stdint.h>

/* 1: a disc whose area symbols leave the console out is started directly (default in the DC TOOLBOX build); 0: never.
   make NM_REGION_BOOT=0|1 */
#ifndef NM_REGION_BOOT
#if defined(NM_TOOLBOX) && NM_TOOLBOX
#define NM_REGION_BOOT 1
#else
#define NM_REGION_BOOT 0
#endif
#endif

/* area bits (the IP.BIN's area symbols) and the console's region */
#define NM_AREA_J 1u
#define NM_AREA_U 2u
#define NM_AREA_E 4u

#define NM_IP_SIZE      0x8000u         /* IP.BIN: 16 sectors */
#define NM_IP_SECTORS   16u
/* The entry into the IP.BIN.  0x3800 (default): bootstrap 1 at 0x8C00B800, after the SEGA license screen code; it starts the
   game (emulator check, LOG R297: ChuChu Rocket ran, read its files and sent CD_PLAY).  0x300: the license screen code at
   0x8C008300, where the ROM enters; from the menu's state it went back to the BIOS (PC in the BIOS's RAM loop 0x8C000776,
   with and without the RAM region patch), so it is not used.  make NM_IP_BOOT_OFF=0x300 to try it. */
#ifndef NM_IP_BOOT_OFF
#define NM_IP_BOOT_OFF  0x3800u
#endif
#define NM_BOOT_MAX     (12u * 1024u * 1024u)   /* the largest boot file accepted (the menu's heap holds it first) */

/* The area bits of an IP.BIN header (n >= 0x40 bytes, user data from its first byte): 0 = not an IP.BIN ("SEGA SEGAKATANA "
   missing) or no known area symbol. */
unsigned nm_region_area(const uint8_t *ip, size_t n);
/* 1 when the disc should be started directly: the console's region is known (one NM_AREA_* bit), the disc's area bits are
   known (non-zero) and leave the console out.  Everything else: 0 (the BIOS hand-off). */
int nm_region_direct(unsigned console, unsigned area);
/* "J" / "U" / "E" / "?" for a console region bit (the screens) */
const char *nm_region_name(unsigned console);
/* the area bits as letters ("U", "JE", ...; "?" for none) into out (>= 4 bytes) */
void nm_region_letters(unsigned area, char *out, size_t n);

/* The product number of an IP.BIN header (0x40, 10 bytes, trailing blanks cut) into out (>= 11 bytes); "" when not one. */
void nm_region_product(const uint8_t *ip, size_t n, char *out, size_t outn);

/* The boot file name (0x60, 16 bytes, blanks cut), e.g. "1ST_READ.BIN".  1 = a plausible ISO9660 name (letters, digits, '_',
   one '.', 1..16 chars), 0 otherwise. */
int nm_region_bootname(const uint8_t *ip, size_t n, char *out, size_t outn);

/* The first track of the high-density area from a GETTOC2 answer (KOS cd_toc_t words: entry[99], first, last; 0xCTTLLLLL with
   C the control nibble, TT the track, LLLLLL the FAD): its FAD when it is a data track (control 4..7: 4, or 6 copy permitted), else 0 (audio 0..3, 8..F, an empty entry). */
uint32_t nm_region_hd_fad(const uint32_t *entry, uint32_t first, uint32_t last);

/* A directory sector (2048 bytes): the record of the file `name` (any case, with or without ";n"; not a directory).
   1 = found (*ext the extent's LBA, *size its size). */
int nm_region_dir_find(const uint8_t *sec, const char *name, uint32_t *ext, uint32_t *size);

/* The ISO9660 primary volume descriptor at the track's sector 16: the root directory's LBA (made absolute with the track's LBA
   when it was written from LBA 0, as nm_gdtex.c) and its sectors (1..32).  fs_lba = the track's LBA (FAD - 150).
   0 ok, -1 not a PVD. */
int nm_region_pvd_root(const uint8_t *pvd, uint32_t fs_lba, uint32_t *root_lba, uint32_t *root_secs, uint32_t *rel);

/* The RAM copy of the IP.BIN (n >= NM_IP_SIZE) made to say the console's region too (R297, review): the area symbol at
   0x30 + k and the area text of slot k (0x3704 + 0x20 * k, 28 bytes; the branch in its first 4 bytes is kept) for the
   console's region k (J 0, U 1, E 2).  The bootstrap passes through these slots (each starts with a branch over its text)
   and a game may read its own IP.BIN at 0x8C008000; the disc itself is never changed.  The texts are those of KallistiOS's
   makeip IP template (utils/makeip, BSD 2-Clause, The KOS Team; the strings every IP.BIN carries).  0 = patched, -1 = not
   an IP.BIN or unknown region (nothing changed). */
int nm_region_patch_ip(uint8_t *ip, size_t n, unsigned console);

/* The layout handed to arch_exec_at: IP.BIN from NM_IP_BOOT_OFF, then the boot file, copied to 0x8C008000 + NM_IP_BOOT_OFF.  The bytes copied
   (whole words) for a boot file of `size` bytes, 0 when the size is not accepted (0, over NM_BOOT_MAX). */
uint32_t nm_region_exec_len(uint32_t size);

/* why nm_plat_region_boot gave up (it returns minus one of these; the menu then hands off to the BIOS as before) */
enum {
    NM_RB_E_INIT = 1,       /* the drive did not initialise (BIOS GD-ROM calls) */
    NM_RB_E_TYPE,           /* not a GD-ROM */
    NM_RB_E_TOC,            /* no high-density TOC, or its first track is not data */
    NM_RB_E_IPREAD,         /* the IP.BIN could not be read */
    NM_RB_E_IPDIFF,         /* the IP.BIN is not the one checked on the card (area or product number differs) */
    NM_RB_E_PVD,            /* no ISO9660 volume */
    NM_RB_E_NOFILE,         /* the boot file is not in the root directory */
    NM_RB_E_SIZE,           /* the boot file's size is not accepted */
    NM_RB_E_MEM,            /* no memory for it */
    NM_RB_E_READ,           /* reading it failed */
    NM_RB_E_ROOM,           /* the copy would reach the stack the start runs on */
    NM_RB_E_ARMED           /* nm_ui: the SD write session is still armed (b4 then refuses CD_PLAY: no CD audio) */
};

#endif
