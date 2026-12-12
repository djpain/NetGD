"""Write tools/netgd-ui/src/ui_font_data.c: the antialiased font atlas of the NetGD screens.

The glyphs are rendered at build time (on the PC, with Pillow / FreeType) from Noto Sans JP (SIL Open Font License 1.1,
see OFL.txt next to this script) and kept as 4-bit coverage bitmaps.  The atlas holds printable ASCII and exactly
the non-ASCII characters that appear in the C string literals of the scanned UI sources (the view builders):

    UI_F_SMALL / BODY / LIST / LISTB   ASCII + every non-ASCII character of the scanned strings
    UI_F_TITLE                         ASCII + the characters of strings written as UI_T("...")
    UI_F_KEY                           ASCII + the non-CJK symbols (arrows, ...) of the scanned strings
    UI_F_BIG                           ASCII without lower case + the characters of strings written as UI_BIG("...")

Usage (from anywhere; paths are relative to the repository):
    py -3 tools/netgd-ui/fonts/gen_font.py            regenerate (needs the font file and Pillow)
    py -3 tools/netgd-ui/fonts/gen_font.py --check    no font needed: exit 1 when a scanned string has a character the
                                                      committed atlas lacks (the host tests run this)
The font file: --font, default C:\\Windows\\Fonts\\NotoSansJP-VF.ttf (the variable font; weights by instance name).
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
UI = os.path.dirname(HERE)
TOOLS = os.path.dirname(UI)
OUT = os.path.join(UI, "src", "ui_font_data.c")
SOURCES = [
    os.path.join(TOOLS, "netgd-menu", "src", "nm_view.c"),
    os.path.join(TOOLS, "netgd-mgr", "src", "mgr_view.c"),
    os.path.join(TOOLS, "netgd-mgr", "src", "mgr_vmul_view.c"),
    os.path.join(UI, "src", "ui_render.c"),
]
DEFAULT_FONT = r"C:\Windows\Fonts\NotoSansJP-VF.ttf"

# id, C name, pixel size, weight instance, charset
FONTS = [
    ("UI_F_SMALL", 13, "Regular", "all"),
    ("UI_F_BODY", 15, "Medium", "all"),
    ("UI_F_LIST", 18, "Medium", "all"),
    ("UI_F_LISTB", 18, "Bold", "all"),
    ("UI_F_TITLE", 24, "Black", "title"),
    ("UI_F_KEY", 13, "Bold", "key"),
    ("UI_F_BIG", 40, "Black", "big"),
]
ASCII = [chr(c) for c in range(0x20, 0x7F)]
# the big font draws one notice in capitals ("RESET THE DREAMCAST NOW"): no lower case, to keep the atlas small
BIG_ASCII = [ch for ch in ASCII if not ch.islower()]
ALWAYS = []                     # the ellipsis that ends a cut text


def tokens(src):
    """C tokens that matter here: identifiers, '(' / ')', string literals (comments and char literals skipped)."""
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        if src.startswith("/*", i):
            j = src.find("*/", i + 2)
            i = n if j < 0 else j + 2
        elif src.startswith("//", i):
            j = src.find("\n", i)
            i = n if j < 0 else j
        elif c == '"':
            j, buf = i + 1, []
            while j < n and src[j] != '"':
                if src[j] == "\\" and j + 1 < n:
                    buf.append(src[j:j + 2])
                    j += 2
                else:
                    buf.append(src[j])
                    j += 1
            yield ("str", "".join(buf))
            i = j + 1
        elif c == "'":
            j = i + 1
            while j < n and src[j] != "'":
                j += 2 if src[j] == "\\" else 1
            i = j + 1
        elif c.isalpha() or c == "_":
            j = i
            while j < n and (src[j].isalnum() or src[j] == "_"):
                j += 1
            yield ("id", src[i:j])
            i = j
        elif c in "()":
            yield (c, c)
            i += 1
        else:
            i += 1


def scan(paths):
    """(all non-ASCII chars, chars in UI_T(...), chars in UI_BIG(...))"""
    every, title, big = set(), set(), set()
    for p in paths:
        if not os.path.exists(p):
            continue
        with open(p, encoding="utf-8") as f:
            toks = list(tokens(f.read()))
        for k, (kind, text) in enumerate(toks):
            if kind != "str":
                continue
            wide = {ch for ch in text if ord(ch) > 0x7E}
            every |= wide
            # the string is inside UI_T( / UI_BIG( when the nearest '(' before it (strings in between allowed) follows
            # the marker
            j = k - 1
            while j >= 0 and toks[j][0] == "str":
                j -= 1
            if j >= 1 and toks[j][0] == "(" and toks[j - 1][0] == "id":
                if toks[j - 1][1] == "UI_T":
                    title |= {ch for ch in text if ord(ch) > 0x7E}
                elif toks[j - 1][1] == "UI_BIG":
                    big |= {ch for ch in text if ord(ch) > 0x7E}
    return every, title, big


def charsets(paths):
    every, title, big = scan(paths)
    key = {ch for ch in every if ord(ch) < 0x3000}
    pick = {"all": every, "title": title, "big": big, "key": key}
    out = {}
    for cid, size, weight, cs in FONTS:
        base = BIG_ASCII if cs == "big" else ASCII
        out[cid] = sorted(set(base) | set(ALWAYS) | pick[cs], key=ord)
    return out


def render(font_path, cid, size, weight, chars):
    from PIL import Image, ImageDraw, ImageFont
    f = ImageFont.truetype(font_path, size)
    f.set_variation_by_name(weight)
    asc, desc = f.getmetrics()
    glyphs, bits = [], bytearray()
    for ch in chars:
        adv = f.getlength(ch)
        l, t, r, b = f.getbbox(ch, anchor="ls")
        w, h = max(0, r - l), max(0, b - t)
        rows = []
        if w and h and ch != " ":
            img = Image.new("L", (w, h), 0)
            ImageDraw.Draw(img).text((-l, -t), ch, font=f, fill=255, anchor="ls")
            px = img.load()
            q = [[(px[x, y] * 15 + 127) // 255 for x in range(w)] for y in range(h)]
            # trim empty rows / columns
            while q and not any(q[0]):
                q.pop(0); t += 1
            while q and not any(q[-1]):
                q.pop()
            if q:
                while not any(row[0] for row in q):
                    q = [row[1:] for row in q]; l += 1
                while not any(row[-1] for row in q):
                    q = [row[:-1] for row in q]
                rows = q
        if not rows:
            w = h = 0
            l = t = 0
        else:
            h, w = len(rows), len(rows[0])
        off = len(bits)
        for row in rows:
            for x in range(0, w, 2):
                hi = row[x]
                lo = row[x + 1] if x + 1 < w else 0
                bits.append(hi << 4 | lo)
        a4 = int(round(adv * 4))
        if not (0 <= w < 256 and 0 <= h < 256 and -128 <= l < 128 and -128 <= t < 128 and 0 <= a4 < 256):
            raise SystemExit("glyph %r of %s out of range" % (ch, cid))
        glyphs.append((ord(ch), w, h, l, t, a4, off))
    return asc, desc, glyphs, bits


def cstr(chars):
    return "".join(ch for ch in chars if ord(ch) > 0x7E)


def generate(font_path):
    sets = charsets(SOURCES)
    out = []
    out.append("/* GENERATED by tools/netgd-ui/fonts/gen_font.py - do not edit.\n"
               "   Glyphs rendered from Noto Sans JP (NotoSansJP-VF.ttf, (c) 2014-2021 Adobe, with Reserved Font Name 'Source'),\n"
               "   licensed under the SIL Open Font License 1.1: tools/netgd-ui/fonts/OFL.txt.  4-bit coverage, ui_font.h. */\n")
    out.append('#include "ui.h"\n#include "ui_font.h"\n')
    # the OFL wants the notice with every copy: in the binaries as well (strings netgd-mgr.elf shows it)
    out.append('const char ui_font_notice[] = "Font: glyphs rendered from Noto Sans JP, Copyright 2014-2021 Adobe '
               '(http://www.adobe.com/), with Reserved Font Name \'Source\'. SIL Open Font License 1.1 '
               '(tools/netgd-ui/fonts/OFL.txt, https://openfontlicense.org)";\n')
    total = 0
    for cid, size, weight, cs in FONTS:
        chars = sets[cid]
        asc, desc, glyphs, bits = render(font_path, cid, size, weight, chars)
        total += len(bits) + 12 * len(glyphs)
        name = cid.lower()
        out.append("\n/* %s: %d px %s, %d glyphs, %d bytes of bits\n   CHARS %s: %s */\n"
                   % (cid, size, weight, len(glyphs), len(bits), cid, cstr(chars)))
        out.append("static const uint8_t %s_bits[%d] = {\n" % (name, max(1, len(bits))))
        line = []
        for k, byte in enumerate(bits or b"\0"):
            line.append("%d," % byte)
            if len(line) == 32:
                out.append("    " + "".join(line) + "\n")
                line = []
        if line:
            out.append("    " + "".join(line) + "\n")
        out.append("};\n")
        out.append("static const ui_glyph_t %s_g[%d] = {\n" % (name, len(glyphs)))
        for cp, w, h, l, t, a4, off in glyphs:
            out.append("    {0x%04X, %d, %d, %d, %d, %d, 0, %d},\n" % (cp, w, h, l, t, a4, off))
        out.append("};\n")
        fonts_line = "    [%s] = {%d, %d, %d, %d, %s_g, %s_bits},\n" % (cid, size, asc, desc, len(glyphs), name, name)
        out.append("#define FONT_%s %s" % (cid, fonts_line.replace("\n", "") + "\n"))
    out.append("\nconst ui_font_t ui_fonts[UI_F_COUNT] = {\n")
    for cid, *_ in FONTS:
        out.append("FONT_%s\n" % cid)
    out.append("};\nconst int ui_font_count = UI_F_COUNT;\n")
    out.append("/* total about %d bytes */\n" % total)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("".join(out))
    print("wrote %s (about %d bytes)" % (OUT, total))


def check():
    want = charsets(SOURCES)
    try:
        with open(OUT, encoding="utf-8") as f:
            text = f.read()
    except OSError:
        print("missing %s" % OUT)
        return 1
    bad = 0
    for cid, *_ in FONTS:
        m = re.search(r"CHARS %s: (.*?) \*/" % cid, text)
        have = set(m.group(1)) if m else set()
        lack = [ch for ch in want[cid] if ord(ch) > 0x7E and ch not in have]
        if lack:
            bad += 1
            print("%s lacks %s: run gen_font.py" % (cid, "".join(lack)))
    if not bad:
        print("font atlas covers the scanned UI strings")
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--font", default=DEFAULT_FONT)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    if a.check:
        sys.exit(check())
    generate(a.font)


if __name__ == "__main__":
    main()
