/* Starting a disc of another region: the pure parts (nm_region.h).  Run on a Japanese Dreamcast with one US disc (LOG R298). */
#include <stdio.h>
#include <string.h>
#include "nm_region.h"

static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int is_ip(const uint8_t *ip, size_t n)
{
    return n >= 0x100 && !memcmp(ip, "SEGA SEGAKATANA ", 16);
}

unsigned nm_region_area(const uint8_t *ip, size_t n)
{
    unsigned a = 0;
    if (!is_ip(ip, n)) return 0;
    if (ip[0x30] == 'J') a |= NM_AREA_J;
    if (ip[0x31] == 'U') a |= NM_AREA_U;
    if (ip[0x32] == 'E') a |= NM_AREA_E;
    return a;
}

int nm_region_direct(unsigned console, unsigned area)
{
    if (console != NM_AREA_J && console != NM_AREA_U && console != NM_AREA_E) return 0;
    if (!area) return 0;
    return (area & console) == 0;
}

const char *nm_region_name(unsigned console)
{
    return console == NM_AREA_J ? "J" : console == NM_AREA_U ? "U" : console == NM_AREA_E ? "E" : "?";
}

void nm_region_letters(unsigned area, char *out, size_t n)
{
    size_t k = 0;
    if (!n) return;
    if ((area & NM_AREA_J) && k + 1 < n) out[k++] = 'J';
    if ((area & NM_AREA_U) && k + 1 < n) out[k++] = 'U';
    if ((area & NM_AREA_E) && k + 1 < n) out[k++] = 'E';
    if (!k && n > 1) out[k++] = '?';
    out[k] = 0;
}

/* `len` bytes at ip + off without the trailing blanks / NULs */
static size_t trimmed(const uint8_t *p, size_t len)
{
    while (len && (p[len - 1] == ' ' || p[len - 1] == 0)) len--;
    return len;
}

void nm_region_product(const uint8_t *ip, size_t n, char *out, size_t outn)
{
    size_t l;
    if (!outn) return;
    out[0] = 0;
    if (!is_ip(ip, n)) return;
    l = trimmed(ip + 0x40, 10);
    if (l >= outn) l = outn - 1;
    for (size_t i = 0; i < l; i++) out[i] = (ip[0x40 + i] >= 0x20 && ip[0x40 + i] < 0x7F) ? (char)ip[0x40 + i] : '?';
    out[l] = 0;
}

int nm_region_bootname(const uint8_t *ip, size_t n, char *out, size_t outn)
{
    size_t l;
    int dots = 0;
    if (outn) out[0] = 0;
    if (!is_ip(ip, n)) return 0;
    l = trimmed(ip + 0x60, 16);
    if (!l || l >= outn) return 0;
    for (size_t i = 0; i < l; i++) {
        int c = ip[0x60 + i];
        if (c == '.') { if (++dots > 1 || i == 0) return 0; }
        else if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return 0;
        out[i] = (char)c;
    }
    out[l] = 0;
    return 1;
}

uint32_t nm_region_hd_fad(const uint32_t *entry, uint32_t first, uint32_t last)
{
    uint32_t f = (first >> 16) & 0xFF, l = (last >> 16) & 0xFF, e;
    if (f < 1 || f > 99 || l < f || l > 99) return 0;
    e = entry[f - 1];
    /* a data track: control 4..7 (4, or 6 = copy permitted); 0..3 audio, 8..F not valid here, 0xFFFFFFFF an empty entry */
    if (e == 0xFFFFFFFFu || ((e >> 28) & 0xC) != 4) return 0;
    return e & 0xFFFFFF;
}

int nm_region_dir_find(const uint8_t *s, const char *name, uint32_t *ext, uint32_t *size)
{
    uint32_t off = 0;
    size_t nl = strlen(name);
    if (!nl || nl > 31) return 0;
    while (off + 34 <= 2048) {
        uint32_t len = s[off], rl;
        if (len == 0) break;                            /* the rest of the sector is padding */
        if (len < 34 || off + len > 2048) break;
        rl = s[off + 32];
        if (33 + rl <= len && !(s[off + 25] & 2) && rl >= nl && (rl == nl || s[off + 33 + nl] == ';')) {
            size_t i;
            for (i = 0; i < nl; i++)
                if (lower(s[off + 33 + i]) != lower((unsigned char)name[i])) break;
            if (i == nl) {
                *ext = le32(s + off + 2);
                *size = le32(s + off + 10);
                return 1;
            }
        }
        off += len;
    }
    return 0;
}

int nm_region_pvd_root(const uint8_t *s, uint32_t fs_lba, uint32_t *root_lba, uint32_t *root_secs, uint32_t *rel)
{
    uint32_t rlba, rsize, secs;
    if (s[0] != 1 || memcmp(s + 1, "CD001", 5) || le16(s + 128) != 2048 || s[156] < 34) return -1;
    rlba = le32(s + 158);
    rsize = le32(s + 166);
    *rel = 0;
    if (rlba < fs_lba + 17) {                           /* written from LBA 0: relative to the track (nm_gdtex.c) */
        if ((uint64_t)rlba + fs_lba > 0xFFFFFF) return -1;
        *rel = fs_lba;
    }
    secs = rsize / 2048 + (rsize % 2048 ? 1 : 0);
    if (!secs) return -1;
    if (secs > 32) secs = 32;
    *root_lba = rlba + *rel;
    *root_secs = secs;
    return 0;
}

uint32_t nm_region_exec_len(uint32_t size)
{
    if (!size || size > NM_BOOT_MAX) return 0;
    return (NM_IP_SIZE - NM_IP_BOOT_OFF) + ((size + 3u) & ~3u);
}

int nm_region_patch_ip(uint8_t *ip, size_t n, unsigned console)
{
    /* The three texts are those of KallistiOS's makeip IP template (utils/makeip), used under its licence:
     *
     * Copyright (C) 2000, 2001, 2002, 2019, 2020 The KOS Team and contributors.  All rights reserved.
     *
     * Redistribution and use in source and binary forms, with or without modification, are permitted provided that the
     * following conditions are met:
     * 1. Redistributions of source code must retain the above copyright notice, this list of conditions and the
     *    following disclaimer.
     * 2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the
     *    following disclaimer in the documentation and/or other materials provided with the distribution.
     *
     * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED
     * WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A
     * PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY
     * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
     * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
     * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
     * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
     * DAMAGE. */
    static const char *const text[3] = { "For JAPAN,TAIWAN,PHILIPINES.", "For USA and CANADA.", "For EUROPE." };
    static const char sym[3] = { 'J', 'U', 'E' };
    int k = console == NM_AREA_J ? 0 : console == NM_AREA_U ? 1 : console == NM_AREA_E ? 2 : -1;
    uint8_t *slot;
    size_t l;
    if (k < 0 || n < NM_IP_SIZE || !is_ip(ip, n)) return -1;
    ip[0x30 + k] = (uint8_t)sym[k];
    slot = ip + 0x3704 + 0x20 * k;
    l = strlen(text[k]);
    memset(slot, ' ', 28);
    memcpy(slot, text[k], l);
    return 0;
}
