"""Synthetic game images with a disc picture (0GDTEX.PVR), for the tests of nm_gdtex.c / nm_pvr.c (run_tests.py
TestDiscArt*) and the screenshot (tools/netgd-ui/shots/menu_shots.py).  Everything here is made from nothing: no real game
data.

    make_pvr(kind, fmt, w, h=None, seed=1, gbix=True)      a PVR texture (kind: tw twmip vq vqmip rect stride)
    ref_decode(pvr)                                       the 128 x 128 RGB565 picture the menu must show (an independent
                                                          reading of the format: whole level decoded, then box / nearest)
    iso_fs(base_lba, files, ...)                          an ISO9660 file system as 2048-byte sectors from base_lba
    gdi_set / cdi_image / cue_redump / cue_cd             the containers: {file name: bytes}
    art_crc(pixels)                                       the CRC menu_host prints for a picture
"""
import struct
import zlib

OUT = 128
BG = (28, 36, 60)


# ---- twiddling and colours ----

def tw(x, y):
    """(x, y) -> twiddled index (bit 0 = y bit 0, bit 1 = x bit 0, ...)"""
    i = 0
    for b in range(11):
        i |= ((y >> b) & 1) << (2 * b)
        i |= ((x >> b) & 1) << (2 * b + 1)
    return i


def to565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def texel_rgb(fmt, v):
    if fmt == 1:
        r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
        return (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)
    if fmt == 0:
        if not v & 0x8000:
            return BG
        r, g, b = (v >> 10) & 31, (v >> 5) & 31, v & 31
        return (r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2)
    a = ((v >> 12) & 15) * 17
    c = [((v >> s) & 15) * 17 for s in (8, 4, 0)]
    return tuple((c[k] * a + BG[k] * (255 - a) + 127) // 255 for k in range(3))


def enc(fmt, a, r, g, b):
    if fmt == 1:
        return to565(r, g, b)
    if fmt == 0:
        return (0x8000 if a >= 128 else 0) | (r >> 3) << 10 | (g >> 3) << 5 | (b >> 3)
    return (a >> 4) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | (b >> 4)


def colour(seed, x, y, w, h):
    """a picture: bands, a ring and a seeded tint; alpha varies across (for the 1555 / 4444 blends)"""
    u, v = x * 256 // w, y * 256 // h
    r = (u * 3 + seed * 40) & 255
    g = (v * 2 + seed * 70) & 255
    b = ((u ^ v) + seed * 25) & 255
    d = (u - 128) ** 2 + (v - 128) ** 2
    if 60 ** 2 < d < 80 ** 2:
        r, g, b = 250, 250, 240
    a = 255 if u < 170 else (0 if v < 128 else 120)
    return a, r, g, b


# ---- PVR ----

def mip16_off(s):
    o, k = 6, 1
    while k < s:
        o += k * k * 2
        k <<= 1
    return o


def mipvq_off(s):
    if s <= 1:
        return 0
    o, k = 1, 2
    while k < s:
        o += (k // 2) ** 2
        k <<= 1
    return o


def level_texels(fmt, s, seed):
    """the s x s level in twiddled order, as 16-bit values"""
    t = [0] * (s * s)
    for y in range(s):
        for x in range(s):
            t[tw(x, y)] = enc(fmt, *colour(seed, x, y, s, s))
    return t


def vq_level(s, seed):
    """the indexes of an s x s VQ level (s/2 blocks a side, twiddled): a pattern over the 256 codebook entries"""
    bl = s // 2
    idx = [0] * (bl * bl)
    for by in range(bl):
        for bx in range(bl):
            idx[tw(bx, by)] = ((bx * 7 + by * 13 + seed * 31) ^ (bx * by)) & 255
    return idx


def vq_codebook(fmt, seed):
    """256 entries of 4 texels (in the block: 0 (0,0), 1 (0,1), 2 (1,0), 3 (1,1)); all 4 differ"""
    cb = []
    for e in range(256):
        for k in range(4):
            a, r, g, b = colour(seed, (e * 5 + k * 64) % 256, (e * 3 + k * 32) % 256, 256, 256)
            cb.append(enc(fmt, a, r, g, b))
    return cb


def make_pvr(kind, fmt, w, h=None, seed=1, gbix=True, gbix_len=8):
    h = h or w
    data = b""
    if kind == "tw":
        data = struct.pack("<%dH" % (w * w), *level_texels(fmt, w, seed))
        df = 0x01
    elif kind == "twmip":
        data = b"\0" * 6
        s = 1
        while s <= w:
            data += struct.pack("<%dH" % (s * s), *level_texels(fmt, s, seed))
            s <<= 1
        assert len(data) == mip16_off(w) + w * w * 2
        df = 0x02
    elif kind in ("vq", "vqmip"):
        data = struct.pack("<1024H", *vq_codebook(fmt, seed))
        if kind == "vq":
            data += bytes(vq_level(w, seed))
            df = 0x03
        else:
            data += b"\x07"                          # the 1 x 1 level
            s = 2
            while s <= w:
                data += bytes(vq_level(s, seed))
                s <<= 1
            assert len(data) == 2048 + mipvq_off(w) + (w // 2) ** 2
            df = 0x04
    elif kind in ("rect", "stride"):
        t = []
        for y in range(h):
            for x in range(w):
                t.append(enc(fmt, *colour(seed, x, y, w, h)))
        data = struct.pack("<%dH" % (w * h), *t)
        df = 0x09 if kind == "rect" else 0x0B
    else:
        raise ValueError(kind)
    body = b"PVRT" + struct.pack("<IBBHHH", len(data) + 8, fmt, df, 0, w, h) + data
    if gbix:
        body = b"GBIX" + struct.pack("<I", gbix_len) + bytes(gbix_len) + body
    return body


def ref_decode(pvr):
    """the 128 x 128 RGB565 picture (a list) the menu shows for these bytes"""
    p = 0
    if pvr[:4] == b"GBIX":
        p = 8 + struct.unpack_from("<I", pvr, 4)[0]
    assert pvr[p:p + 4] == b"PVRT"
    fmt, df, _, w, h = struct.unpack_from("<BBHHH", pvr, p + 8)
    base = p + 16
    out = [to565(*BG)] * (OUT * OUT)
    if df in (0x09, 0x0B):
        if w >= h:
            dw, dh = OUT, max(1, h * OUT // w)
        else:
            dw, dh = max(1, w * OUT // h), OUT
        dx, dy = (OUT - dw) // 2, (OUT - dh) // 2
        for oy in range(dh):
            sy = (2 * oy + 1) * h // (2 * dh)
            for ox in range(dw):
                sx = (2 * ox + 1) * w // (2 * dw)
                v = struct.unpack_from("<H", pvr, base + 2 * (sy * w + sx))[0]
                out[(dy + oy) * OUT + dx + ox] = to565(*texel_rgb(fmt, v))
        return out
    lv = w if df in (0x01, 0x03) else min(w, OUT)
    img = [[None] * lv for _ in range(lv)]          # the level as (r, g, b)
    if df in (0x01, 0x02):
        off = base + (0 if df == 0x01 else mip16_off(lv))
        for y in range(lv):
            for x in range(lv):
                img[y][x] = texel_rgb(fmt, struct.unpack_from("<H", pvr, off + 2 * tw(x, y))[0])
    else:
        cb = struct.unpack_from("<1024H", pvr, base)
        off = base + 2048 + (0 if df == 0x03 else mipvq_off(lv))
        for by in range(lv // 2):
            for bx in range(lv // 2):
                e = pvr[off + tw(bx, by)]
                for k in range(4):
                    img[2 * by + (k & 1)][2 * bx + (k >> 1)] = texel_rgb(fmt, cb[e * 4 + k])
    if lv >= OUT:
        f = lv // OUT
        for oy in range(OUT):
            for ox in range(OUT):
                s = [0, 0, 0]
                for j in range(f):
                    for i in range(f):
                        c = img[oy * f + j][ox * f + i]
                        s[0] += c[0]; s[1] += c[1]; s[2] += c[2]
                out[oy * OUT + ox] = to565(s[0] // (f * f), s[1] // (f * f), s[2] // (f * f))
    else:
        f = OUT // lv
        for oy in range(OUT):
            for ox in range(OUT):
                out[oy * OUT + ox] = to565(*img[oy // f][ox // f])
    return out


def art_crc(px):
    return "%08X" % (zlib.crc32(struct.pack("<%dH" % len(px), *px)) & 0xFFFFFFFF)


# ---- ISO9660 ----

def _both16(v):
    return struct.pack("<H", v) + struct.pack(">H", v)


def _both32(v):
    return struct.pack("<I", v) + struct.pack(">I", v)


def _dirrec(name, lba, size, is_dir=False):
    n = name if isinstance(name, bytes) else name.encode("ascii")
    ln = 33 + len(n)
    ln += ln & 1
    r = bytearray(ln)
    r[0] = ln
    r[2:10] = _both32(lba)
    r[10:18] = _both32(size)
    r[18:25] = bytes([99, 12, 13, 0, 0, 0, 0])
    r[25] = 2 if is_dir else 0
    r[28:32] = _both16(1)
    r[32] = len(n)
    r[33:33 + len(n)] = n
    return bytes(r)


def iso_fs(base_lba, files, place=None, rel=False, pad_root=0, title="SYNTHETIC GAME"):
    """{name: bytes} -> the file system as bytes (2048-byte sectors from base_lba: 16 system sectors (an IP.BIN header), the
    PVD, the terminator, the root directory, the files).  place: {name: sector index} puts a file there (later than the
    others; the gap is zeros).  rel: extents counted from the track (an image written from LBA 0).  pad_root: that many
    dummy entries before the files (a root directory of several sectors)."""
    names = sorted(files)
    recs = [(b"\x00", True), (b"\x01", True)] + [("DUMMY%03d.TXT;1" % i, False) for i in range(pad_root)] + \
           [(n + ";1", False) for n in names]
    # root size: records do not cross sectors
    sizes = []
    cur = 0
    for nm, _ in recs:
        ln = 33 + len(nm if isinstance(nm, bytes) else nm.encode())
        ln += ln & 1
        if cur + ln > 2048:
            sizes.append(cur)
            cur = 0
        cur += ln
    sizes.append(cur)
    root_secs = len(sizes)
    root_at = 18
    nxt = root_at + root_secs
    where = {}
    for n in names:
        if place and n in place:
            continue
        where[n] = nxt
        nxt += (len(files[n]) + 2047) // 2048 or 1
    for n in names:
        if place and n in place:
            assert place[n] >= nxt, "placed file overlaps"
            where[n] = place[n]
            nxt = place[n] + ((len(files[n]) + 2047) // 2048 or 1)
    total = nxt
    img = bytearray(total * 2048)
    ip = bytearray(256)
    ip[0:16] = b"SEGA SEGAKATANA "
    ip[0x80:0x100] = title.encode("ascii").ljust(128)
    img[0:256] = ip
    off = 0 if rel else base_lba
    # root directory
    data = bytearray()
    cur_sec = bytearray()
    for nm, is_dir in recs:
        if nm == b"\x00" or nm == b"\x01":
            r = _dirrec(nm, root_at + off, root_secs * 2048, True)
        elif nm.startswith("DUMMY"):
            r = _dirrec(nm, root_at + off, 1)
        else:
            n = nm[:-2]
            r = _dirrec(nm, where[n] + off, len(files[n]))
        if len(cur_sec) + len(r) > 2048:
            data += cur_sec.ljust(2048, b"\0")
            cur_sec = bytearray()
        cur_sec += r
    data += cur_sec.ljust(2048, b"\0")
    img[root_at * 2048:root_at * 2048 + len(data)] = data
    pvd = bytearray(2048)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    pvd[40:72] = b"SYNTH".ljust(32)
    pvd[80:88] = _both32(total + off)
    pvd[120:124] = _both16(1)
    pvd[124:128] = _both16(1)
    pvd[128:132] = _both16(2048)
    pvd[156:156 + 34] = _dirrec(b"\x00", root_at + off, root_secs * 2048, True)
    pvd[881] = 1
    img[16 * 2048:17 * 2048] = pvd
    img[17 * 2048] = 255
    img[17 * 2048 + 1:17 * 2048 + 6] = b"CD001"
    img[17 * 2048 + 6] = 1
    for n in names:
        img[where[n] * 2048:where[n] * 2048 + len(files[n])] = files[n]
    return bytes(img)


def sectors(fs):
    return [fs[i:i + 2048] for i in range(0, len(fs), 2048)]


def _msf(lba):
    f = lba + 150
    return bytes([((f // 4500) // 10) << 4 | (f // 4500) % 10, ((f // 75 % 60) // 10) << 4 | (f // 75 % 60) % 10,
                  ((f % 75) // 10) << 4 | (f % 75) % 10])


def raw(secs, lba0, mode=1):
    """2048-byte sectors -> raw 2352-byte ones (sync, header, [subheader,] data, zero EDC/ECC)"""
    out = bytearray()
    for i, s in enumerate(secs):
        head = b"\x00" + b"\xFF" * 10 + b"\x00" + _msf(lba0 + i) + bytes([mode])
        if mode == 1:
            out += head + s + bytes(288)
        else:
            out += head + b"\0\0\x08\0\0\0\x08\0" + s + bytes(280)
    return bytes(out)


def m2_2336(secs):
    return b"".join(b"\0\0\x08\0\0\0\x08\0" + s + bytes(280) for s in secs)


# ---- containers ----

def gdi_set(fs, ss=2048, split=None, quoted=False):
    """a GDI: track 1 (data), 2 (audio), 3 at 45000 with the file system.  split=(n3, audio): track 3 holds the first n3
    sectors, an audio track of `audio` sectors follows, and track 5 holds the file system from 45000 + n3 + audio on."""
    secs = sectors(fs)
    t3 = secs if not split else secs[:split[0]]
    files = {"track01.bin": raw([bytes(2048)] * 300, 0), "track02.raw": bytes(2352 * 600)}
    name3 = "track 03.bin" if quoted else "track03.bin"
    files[name3] = raw(t3, 45000) if ss == 2352 else b"".join(t3)
    lines = ["1 0 4 2352 track01.bin 0", "2 450 0 2352 track02.raw 0",
             "3 45000 4 %d %s 0" % (ss, '"%s"' % name3 if quoted else name3)]
    if split:
        n3, au = split
        l4, l5 = 45000 + n3, 45000 + n3 + au
        files["track04.raw"] = bytes(2352 * au)
        t5 = secs[n3 + au:]
        files["track05.bin"] = raw(t5, l5) if ss == 2352 else b"".join(t5)
        lines += ["4 %d 0 2352 track04.raw 0" % l4, "5 %d 4 %d track05.bin 0" % (l5, ss)]
    files["disc.gdi"] = ("%d\r\n" % len(lines) + "\r\n".join(lines) + "\r\n").encode()
    return files


_MARK = bytes([0, 0, 1, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF])


def _cdi_record(ver, name, pregap, length, mode, start, total, rmode, extra_t0=False, dj4=False, ext78=True):
    r = struct.pack("<I", 1 if extra_t0 else 0) + (bytes(8) if extra_t0 else b"")
    r += _MARK + _MARK + bytes(4) + bytes([len(name)]) + name + bytes(11 + 4 + 4)
    r += struct.pack("<I", 0x80000000 if dj4 else 0) + (bytes(8) if dj4 else b"")
    r += bytes(2) + struct.pack("<II", pregap, length) + bytes(6) + struct.pack("<I", mode) + bytes(12)
    r += struct.pack("<II", start, total) + bytes(16) + struct.pack("<I", rmode) + bytes(29)
    if ver != 2:
        r += bytes(5) + struct.pack("<I", 0xFFFFFFFF if ext78 else 0) + (bytes(78) if ext78 else b"")
    return r


def cdi_image(ver, fs_secs, data_lba=11702, ss=2048, audio=True, extra_tracks=0, dj4=False, mode=2):
    """A self-boot style CDI: session 1 one audio track (300 sectors at LBA 0), session 2 the data track (mode 1 or 2,
    stored as ss bytes a sector) at data_lba, pregaps 150.  extra_tracks: that many more audio tracks in session 1
    (a descriptor longer than the last 4 KiB).  ver: 2, 3 or 35."""
    data = bytearray()
    sessions = []
    tracks1 = []
    if audio:
        n = 300
        lba = 0
        for k in range(1 + extra_tracks):
            tracks1.append(("audio", 150, n, 0, lba + 150 - 150, 150 + n, 2))
            data += bytes(2352 * (150 + n))
            lba += 150 + n
        sessions.append(tracks1)
    if ss == 2048:
        body = b"".join(fs_secs)
    elif ss == 2336:
        body = m2_2336(fs_secs)
    else:
        body = raw(fs_secs, data_lba, mode)
    rmode = {2048: 0, 2336: 1, 2352: 2}[ss]
    sessions.append([("data", 150, len(fs_secs), mode, data_lba + 150 - 150, 150 + len(fs_secs), rmode)])
    data += bytes(ss * 150) + body
    desc = struct.pack("<H", len(sessions))
    for s in sessions:
        desc += struct.pack("<H", len(s))
        for (nm, pregap, length, md, start, total, rm) in s:
            desc += _cdi_record(ver, b"synthetic.cdi", pregap, length, md, start, total, rm, dj4=dj4)
        desc += bytes(12 if ver == 2 else 13)
    desc_start = len(data)
    v = {2: 0x80000004, 3: 0x80000005, 35: 0x80000006}[ver]
    flen = desc_start + len(desc) + 8
    off = flen - desc_start if ver == 35 else desc_start
    return bytes(data) + desc + struct.pack("<II", v, off)


def _t(lba):
    return "%02d:%02d:%02d" % (lba // 4500, lba // 75 % 60, lba % 75)


def cue_redump(fs, split=None):
    """A Redump GD-ROM cue/bin set (one file a track, the HD area from 45000), raw Mode 1 sectors.  split as gdi_set; the
    audio track's file holds a 150-sector INDEX 00 pregap."""
    secs = sectors(fs)
    files = {"Game (Track 1).bin": raw([bytes(2048)] * 300, 0), "Game (Track 2).bin": bytes(2352 * 750)}
    cue = ['REM SINGLE-DENSITY AREA', 'FILE "Game (Track 1).bin" BINARY', '  TRACK 01 MODE1/2352', '    INDEX 01 00:00:00',
           'FILE "Game (Track 2).bin" BINARY', '  TRACK 02 AUDIO', '    INDEX 00 00:00:00', '    INDEX 01 00:02:00',
           'REM HIGH-DENSITY AREA']
    if not split:
        files["Game (Track 3).bin"] = raw(secs, 45000)
        cue += ['FILE "Game (Track 3).bin" BINARY', '  TRACK 03 MODE1/2352', '    INDEX 01 00:00:00']
    else:
        n3, au = split
        files["Game (Track 3).bin"] = raw(secs[:n3], 45000)
        files["Game (Track 4).bin"] = bytes(2352 * au)
        files["Game (Track 5).bin"] = raw(secs[n3 + au:], 45000 + n3 + au)
        cue += ['FILE "Game (Track 3).bin" BINARY', '  TRACK 03 MODE1/2352', '    INDEX 01 00:00:00',
                'FILE "Game (Track 4).bin" BINARY', '  TRACK 04 AUDIO', '    INDEX 00 00:00:00', '    INDEX 01 00:02:00',
                'FILE "Game (Track 5).bin" BINARY', '  TRACK 05 MODE1/2352', '    INDEX 01 00:00:00']
    files["Game.cue"] = ("\r\n".join(cue) + "\r\n").encode()
    return files


def cue_cd(fs_secs, audio=1500, data_lba=None):
    """A CD's cue: one BINARY file, track 1 audio (`audio` sectors), track 2 MODE2/2352 with a 150-sector INDEX 00."""
    lba = data_lba if data_lba is not None else audio + 150
    body = bytes(2352 * audio) + bytes(2352 * 150) + raw(fs_secs, lba, 2)
    cue = ['FILE "disc.bin" BINARY', '  TRACK 01 AUDIO', '    INDEX 01 00:00:00', '  TRACK 02 MODE2/2352',
           '    INDEX 00 %s' % _t(audio), '    INDEX 01 %s' % _t(audio + 150)]
    return {"disc.bin": body, "disc.cue": ("\n".join(cue) + "\n").encode()}
