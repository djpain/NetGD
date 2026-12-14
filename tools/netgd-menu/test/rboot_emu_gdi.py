"""R297: a GD-ROM image (GDI) for the emulator check of the direct start (test/rboot_emu_kos.c, make rbtest).

    py -3 tools/netgd-menu/test/rboot_emu_gdi.py --ip <IP.BIN source> --boot rbtest.bin --out <folder> [--area JUE]

The IP.BIN comes from the user's own disc and is never kept in the repository: --ip is a 32 KiB IP.BIN, or a GD-ROM's
track 3 file (2048-byte sectors, or 2352 raw with --raw: its first 16 sectors).  --area rewrites the area symbols of the copy
(the emulator's BIOS must accept the disc to boot stage 1; the direct start itself never looks at them), and the boot file
name is set to 1ST_READ.BIN.  Track 3 holds the IP.BIN and an ISO9660 file system (from LBA 45000) with the boot file as
1ST_READ.BIN; tracks 1 and 2 are small fillers.  Written to <folder>: disc.gdi, track01.bin, track02.raw, track03.bin.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gdtex_fixtures as fx  # noqa: E402


def read_ip(path, raw):
    with open(path, "rb") as f:
        data = f.read(16 * (2352 if raw else 2048))
    if raw:
        data = b"".join(data[i * 2352 + 16:i * 2352 + 16 + 2048] for i in range(16))
    if len(data) < 0x8000 or data[:16] != b"SEGA SEGAKATANA ":
        sys.exit("%s: no IP.BIN (SEGA SEGAKATANA) in its first 16 sectors" % path)
    return bytearray(data[:0x8000])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ip", required=True)
    ap.add_argument("--raw", action="store_true", help="--ip is a raw 2352-byte track file")
    ap.add_argument("--boot", required=True, help="the unscrambled boot file (make rbtest: rbtest.bin)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--area", default=None, help="area symbols of the copy, e.g. JUE")
    ap.add_argument("--mkisofs", default=None, help="build track 3's file system with this mkisofs (path tables, as the BIOS "
                    "wants them) instead of the minimal one of gdtex_fixtures")
    a = ap.parse_args()
    ip = read_ip(a.ip, a.raw)
    if a.area is not None:
        ip[0x30:0x38] = a.area.encode("ascii").ljust(8)[:8]
    ip[0x60:0x70] = b"1ST_READ.BIN".ljust(16)
    with open(a.boot, "rb") as f:
        boot = f.read()
    if a.mkisofs:
        tmp = tempfile.mkdtemp()
        try:
            os.makedirs(os.path.join(tmp, "root"))
            with open(os.path.join(tmp, "root", "1ST_READ.BIN"), "wb") as f:
                f.write(boot)
            iso = os.path.join(tmp, "t3.iso")
            subprocess.run([a.mkisofs, "-C", "0,45000", "-V", "RBTEST", "-l", "-o", iso, os.path.join(tmp, "root")],
                           check=True, stdin=subprocess.DEVNULL)
            with open(iso, "rb") as f:
                fs = bytearray(f.read())
        finally:
            shutil.rmtree(tmp, True)
    else:
        fs = bytearray(fx.iso_fs(45000, {"1ST_READ.BIN": boot}))
    fs[0:0x8000] = ip                                       # sectors 0..15: the IP.BIN (iso_fs leaves them for it)
    # the PVD's volume space size counts from LBA 0 (some mkisofs builds write only the track's sectors; a BIOS then finds
    # the boot file's extent past the volume's end and does not boot the disc)
    vss = 45000 + len(fs) // 2048
    fs[16 * 2048 + 80:16 * 2048 + 88] = vss.to_bytes(4, "little") + vss.to_bytes(4, "big")
    os.makedirs(a.out, exist_ok=True)
    t1 = fx.iso_fs(0, {"README.TXT": b"filler\r\n"})
    t1 = t1 + bytes(300 * 2048 - len(t1)) if len(t1) < 300 * 2048 else t1
    with open(os.path.join(a.out, "track01.bin"), "wb") as f:
        f.write(t1)
    with open(os.path.join(a.out, "track02.raw"), "wb") as f:
        f.write(bytes(2352 * 300))
    with open(os.path.join(a.out, "track03.bin"), "wb") as f:
        f.write(fs)
    with open(os.path.join(a.out, "disc.gdi"), "w", newline="\r\n") as f:
        f.write("3\n1 0 4 2048 track01.bin 0\n2 450 0 2352 track02.raw 0\n3 45000 4 2048 track03.bin 0\n")
    print("wrote %s (track 3: %d sectors, boot file %d bytes)" % (os.path.join(a.out, "disc.gdi"), len(fs) // 2048, len(boot)))


if __name__ == "__main__":
    main()
