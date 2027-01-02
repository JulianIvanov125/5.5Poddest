/***************************************************************************
 *              __________                   __    __________
 *   Open       \______   \_______    ____  |  | __\______   \  ____  ___  ___
 *   Source      |     ___/\_  __ \  /  _ \ |  |/ / |    |  _/ /  _ \ \  \/  /
 *   Player      |    |     |  | \/ (  <_> )|    <  |    |   \(  <_> ) >    <
 *   Firmware    |____|     |__|     \____/ |__|_ \ |______  / \____/ /__/\_ \
 *                                               \/        \/               \/
 *
 * Custom firmware for the iPod Video, 5th generation (5G and 5.5G).
 * Not affiliated with or endorsed by Apple Inc.
 *
 * iPod UI shell: a song's copyright line
 *
 * Copyright (C) 2026 the ProkBox5g contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

/* RockWheel notes the line of every song while it scans the library. Here
 * an opened album reads it from its first song: nothing to keep, and nothing
 * to go stale. */
#include "config.h"
#include <stdint.h>
#include <string.h>
#include "string-extra.h"
#include "file.h"
#include "system.h"
#include "rbunicode.h"
#include "ipodui/copyline.h"

#define RAW_MAX     256         /* of the text in the file */
#define STEPS_MAX   200         /* frames, blocks or atoms looked at */

static uint32_t be32(const unsigned char *p)
{
    return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0];
}

static uint32_t sync32(const unsigned char *p)
{
    return (uint32_t)(p[0] & 0x7f) << 21 | (p[1] & 0x7f) << 14
           | (p[2] & 0x7f) << 7 | (p[3] & 0x7f);
}

static bool get(int fd, void *p, size_t n)
{
    return read(fd, p, n) == (ssize_t)n;
}

/* UTF-8 to one line: a sound recording's (P), which the fonts lack, spelt
 * out; line ends and runs of blanks are one blank */
static bool put(const char *s, const char *end, char *buf, size_t len)
{
    size_t n = 0;

    while (s < end && *s && n + 4 < len)
    {
        unsigned char c = *s;

        if (end - s >= 3 && !memcmp(s, "\xe2\x84\x97", 3))
        {
            memcpy(buf + n, "(P)", 3);
            n += 3;
            s += 3;
            continue;
        }
        if (c <= ' ')
        {
            if (n > 0 && buf[n - 1] != ' ')
                buf[n++] = ' ';
            s++;
            continue;
        }
        buf[n++] = *s++;
        while (s < end && (*s & 0xc0) == 0x80 && n + 1 < len)
            buf[n++] = *s++;
    }
    while (n > 0 && buf[n - 1] == ' ')
        n--;
    buf[n] = '\0';
    return n > 0;
}

/* -- ID3v2: TCOP (TCR in 2.2) -- */

static bool id3_text(const unsigned char *p, size_t n, char *buf, size_t len)
{
    char out[RAW_MAX * 2];
    size_t o = 0, i = 1;
    bool le = false;

    if (n < 2)
        return false;
    if (p[0] == 3)
        return put((const char *)p + 1, (const char *)p + n, buf, len);
    if (p[0] == 1 && n >= 3)
    {
        le = p[1] == 0xff;
        i = 3;
    }
    while (i < n && o + 4 < sizeof(out))
    {
        unsigned long c = p[i++];

        if (p[0] != 0)
        {
            if (i >= n)
                break;
            c = le ? c | (unsigned long)p[i] << 8 : c << 8 | p[i];
            i++;
            if (c >= 0xd800 && c < 0xe000)
                continue;               /* no such letters in the fonts */
        }
        if (!c)
            break;
        o = utf8encode(c, (unsigned char *)out + o) - (unsigned char *)out;
    }
    return put(out, out + o, buf, len);
}

static bool id3_find(int fd, const unsigned char *hdr, char *buf, size_t len)
{
    unsigned char f[RAW_MAX];
    int ver = hdr[3], k, hl = ver == 2 ? 6 : 10;
    off_t at = 10, end = 10 + (off_t)sync32(hdr + 6);

    if (ver < 2 || ver > 4)
        return false;
    if (ver > 2 && (hdr[5] & 0x40))     /* an extended header */
    {
        if (lseek(fd, at, SEEK_SET) < 0 || !get(fd, f, 4))
            return false;
        at += ver == 4 ? sync32(f) : be32(f) + 4;
    }
    for (k = 0; k < STEPS_MAX && at + hl < end; k++)
    {
        uint32_t n;
        bool it;

        if (lseek(fd, at, SEEK_SET) < 0 || !get(fd, f, hl) || !f[0])
            return false;
        n = ver == 2 ? be32(f + 2) & 0xffffff
            : ver == 4 ? sync32(f + 4) : be32(f + 4);
        it = ver == 2 ? !memcmp(f, "TCR", 3) : !memcmp(f, "TCOP", 4);
        if (n > (uint32_t)(end - at))
            return false;
        if (it)
        {
            n = MIN(n, sizeof(f));
            return get(fd, f, n) && id3_text(f, n, buf, len);
        }
        at += hl + n;
    }
    return false;
}

/* -- FLAC: the Vorbis comment COPYRIGHT -- */

static bool flac_find(int fd, char *buf, size_t len)
{
    unsigned char b[RAW_MAX];
    off_t at = 4;
    int k;

    for (k = 0; k < STEPS_MAX; k++)
    {
        uint32_t n, i;

        if (lseek(fd, at, SEEK_SET) < 0 || !get(fd, b, 4))
            return false;
        at += 4;
        if ((b[0] & 0x7f) != 4)
        {
            if (b[0] & 0x80)
                return false;
            at += be32(b) & 0xffffff;
            continue;
        }
        if (!get(fd, b, 4) || lseek(fd, le32(b), SEEK_CUR) < 0
            || !get(fd, b, 4))
            return false;
        for (n = le32(b), i = 0; i < n && i < STEPS_MAX; i++)
        {
            uint32_t l, have;

            if (!get(fd, b, 4))
                return false;
            l = le32(b);
            have = MIN(l, sizeof(b));
            if (!get(fd, b, have))
                return false;
            if (have > 10 && !strncasecmp((char *)b, "COPYRIGHT=", 10))
                return put((char *)b + 10, (char *)b + have, buf, len);
            if (l > have && lseek(fd, l - have, SEEK_CUR) < 0)
                return false;
        }
        return false;
    }
    return false;
}

/* -- MP4: moov.udta.meta.ilst.cprt.data -- */

static bool mp4_find(int fd, off_t end, char *buf, size_t len)
{
    static const char path[][5] = { "moov", "udta", "meta", "ilst", "cprt",
                                    "data" };
    unsigned char b[RAW_MAX];
    off_t at = 0;
    unsigned want = 0;
    int k;

    for (k = 0; k < STEPS_MAX && at + 8 <= end; k++)
    {
        uint32_t n;

        if (lseek(fd, at, SEEK_SET) < 0 || !get(fd, b, 8))
            return false;
        n = be32(b);
        if (n < 8 || n > (uint32_t)(end - at))
            return false;               /* 64-bit sizes: no music file */
        if (memcmp(b + 4, path[want], 4))
        {
            at += n;
            continue;
        }
        end = at + n;
        at += want == 2 ? 12 : 8;       /* meta has a version */
        if (++want == ARRAYLEN(path))
        {
            n = MIN((uint32_t)(end - at), sizeof(b));
            return n > 8 && get(fd, b, n)
                   && put((char *)b + 8, (char *)b + n, buf, len);
        }
    }
    return false;
}

bool copyline_read(const char *path, char *buf, size_t len)
{
    unsigned char hdr[10];
    bool ok = false;
    int fd = open(path, O_RDONLY);

    *buf = '\0';
    if (fd < 0)
        return false;
    if (get(fd, hdr, sizeof(hdr)))
    {
        if (!memcmp(hdr, "ID3", 3))
            ok = id3_find(fd, hdr, buf, len);
        else if (!memcmp(hdr, "fLaC", 4))
            ok = flac_find(fd, buf, len);
        else if (!memcmp(hdr + 4, "ftyp", 4))
            ok = mp4_find(fd, lseek(fd, 0, SEEK_END), buf, len);
    }
    close(fd);
    return ok;
}
