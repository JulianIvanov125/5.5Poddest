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
 * Copyright (C) 2026 prokopto-dev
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
/* A synced song's title from the song database (itdbname.h) */
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#ifdef ITDBNAME_HOST                    /* tests/itdbname: plain POSIX */
#include <fcntl.h>
#include <unistd.h>
#define LOCK()
#define UNLOCK()
#define yield() do { } while (0)
#else
#include "config.h"
#include "kernel.h"
#include "file.h"
static struct mutex mtx;
static bool mtx_ready;
/* threads switch only where they wait, so the first caller sets it up */
#define LOCK()   do { if (!mtx_ready) { mutex_init(&mtx); mtx_ready = true; } \
                      mutex_lock(&mtx); } while (0)
#define UNLOCK() mutex_unlock(&mtx)
#endif
#include "itdbname.h"

#ifndef ITDBNAME_DB
#define ITDBNAME_DB "/iPod_Control/iTunes/iTunesDB"
#endif
#define WIN     8192                    /* streamed reads: whole sectors */
static uint8_t win[WIN] __attribute__((aligned(32)));
static uint32_t win_off, win_len, db_len;
static int db_fd;

/* Where each song is, made by one pass over the database (a pass per lookup
 * held the storage for minutes at a library walk). Songs past the table are
 * looked for from its end on. */
#ifndef ITDBNAME_SONGS
#define ITDBNAME_SONGS  4096            /* 32 KB */
#endif
static struct { uint32_t hash, off; } song[ITDBNAME_SONGS];
static uint32_t songs;
static uint32_t idx_len;                /* the database it is of; 0: none */
static uint32_t rest_off, rest_n, rest_end; /* the songs past the table */

/* n <= 64 bytes of the file at off, or NULL */
static const uint8_t *at(uint32_t off, uint32_t n)
{
    if (off > db_len || n > db_len - off)
        return NULL;
    if (off < win_off || off + n > win_off + win_len)
    {
        uint32_t o = off & ~511u, want = db_len - o;
        if (want > WIN)
            want = WIN;
        win_len = 0;
        if (lseek(db_fd, o, SEEK_SET) != (off_t)o
            || read(db_fd, win, want) != (ssize_t)want)
            return NULL;
        yield();                        /* the shell goes on meanwhile */
        win_off = o;
        win_len = want;
    }
    return win + (off - win_off);
}

static uint32_t rd32(const uint8_t *p)
{
    return p[0] | p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* A chunk's header at off inside [.., end): its header and total length */
static bool chunk(uint32_t off, uint32_t end, const char *tag,
                  uint32_t *hl, uint32_t *tl)
{
    const uint8_t *h = off < end && end - off >= 12 ? at(off, 12) : NULL;

    if (!h || memcmp(h, tag, 4))
        return false;
    *hl = rd32(h + 4);
    *tl = rd32(h + 8);
    return *hl >= 12 && *hl <= end - off;
}

static int fold(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c == ':' ? '/' : c;
}

/* The location text (n bytes at off) against the path, letter case aside */
static bool same_path(uint32_t off, uint32_t n, bool wide, const char *path)
{
    uint32_t step = wide ? 2 : 1;

    if (n != strlen(path) * step)
        return false;
    for (; n; n -= step, off += step, path++)
    {
        const uint8_t *c = at(off, step);
        if (!c || (wide && c[1]) || fold(c[0]) != fold((unsigned char)*path))
            return false;
    }
    return true;
}

/* The title text to UTF-8, cut at a whole character */
static bool copy_title(uint32_t off, uint32_t n, bool wide, char *buf,
                       size_t size)
{
    size_t o = 0;

    while (n >= (wide ? 2u : 1u))
    {
        const uint8_t *c = at(off, wide ? 2 : 1);
        uint32_t u;
        char e[4];
        int k = 0;

        if (!c)
            return false;
        if (!wide)
        {
            /* the whole UTF-8 character at once */
            int len = c[0] < 0x80 ? 1 : c[0] < 0xe0 ? 2 : c[0] < 0xf0 ? 3 : 4;
            if (n < (uint32_t)len || !(c = at(off, len)))
                break;
            memcpy(e, c, len);
            k = len;
            off += len;
            n -= len;
        }
        else
        {
            u = c[0] | c[1] << 8;
            off += 2;
            n -= 2;
            if (u >= 0xd800 && u < 0xdc00 && n >= 2 && (c = at(off, 2)))
            {
                uint32_t v = c[0] | c[1] << 8;
                if (v >= 0xdc00 && v < 0xe000)
                {
                    u = 0x10000 + ((u - 0xd800) << 10) + (v - 0xdc00);
                    off += 2;
                    n -= 2;
                }
            }
            if (u >= 0xd800 && u < 0xe000)
                u = 0xfffd;
            if (u < 0x80)
                e[k++] = u;
            else
            {
                if (u < 0x800)
                    e[k++] = 0xc0 | u >> 6;
                else
                {
                    if (u < 0x10000)
                        e[k++] = 0xe0 | u >> 12;
                    else
                    {
                        e[k++] = 0xf0 | u >> 18;
                        e[k++] = 0x80 | (u >> 12 & 63);
                    }
                    e[k++] = 0x80 | (u >> 6 & 63);
                }
                e[k++] = 0x80 | (u & 63);
            }
        }
        if (!e[0] || o + k >= size)
            break;
        memcpy(buf + o, e, k);
        o += k;
    }
    buf[o] = 0;
    return o > 0;
}

/* The song chunk at p: its total length in *tl. path: is it that one (*hit)
 * and the text 'what' of it; hash: its location's. false: damaged */
struct text { uint32_t off, len; bool wide; };
static uint32_t mix(uint32_t h, int c)
{
    return (h ^ (uint32_t)fold(c)) * 16777619u;
}

static bool song_at(uint32_t p, uint32_t end, uint32_t *tl, const char *path,
                    uint32_t what, bool *hit, struct text *t, uint32_t *hash)
{
    uint32_t hl, q, ol, ot;

    if (!chunk(p, end, "mhit", &hl, tl) || *tl < hl || *tl > end - p)
        return false;
    for (q = p + hl; q < p + *tl; q += ot)
    {
        const uint8_t *m;
        uint32_t type, len;
        bool wide;

        if (!chunk(q, p + *tl, "mhod", &ol, &ot) || ot < ol
            || ot > p + *tl - q)
            return false;
        if (ot < 40 || !(m = at(q, 40)))
            continue;
        type = rd32(m + 12);
        wide = rd32(m + 24) != 2;
        len = rd32(m + 28);
        if (len > ot - 40)
            continue;
        if (path && type == what)
        {
            t->off = q + 40;
            t->len = len;
            t->wide = wide;
        }
        else if (type == 2 && path)
            *hit = *hit || same_path(q + 40, len, wide, path);
        else if (type == 2)
        {
            uint32_t h = 2166136261u, o = q + 40, step = wide ? 2 : 1;
            for (; len >= step; len -= step, o += step)
            {
                const uint8_t *c = at(o, step);
                if (!c)
                    return false;
                h = mix(h, c[0]);
            }
            *hash = h;
        }
    }
    return true;
}

static bool index_songs(void)
{
    uint32_t hl, tl, sd, sl, st, p, i, n, end;

    songs = idx_len = rest_n = 0;
    if (!chunk(0, db_len, "mhbd", &hl, &tl) || tl > db_len)
        return false;
    for (sd = hl; chunk(sd, db_len, "mhsd", &sl, &st); sd += st)
    {
        const uint8_t *h = at(sd, 16);

        if (!h || st < sl || st > db_len - sd)
            return false;
        if (rd32(h + 12) != 1)
        {
            if (!st)
                return false;
            continue;                   /* playlists, albums, ... */
        }
        end = sd + st;
        if (!chunk(sd + sl, end, "mhlt", &hl, &n))
            return false;
        for (i = 0, p = sd + sl + hl; i < n && songs < ITDBNAME_SONGS;
             i++, p += tl)
        {
            uint32_t hash = 0;
            if (!song_at(p, end, &tl, NULL, 0, NULL, NULL, &hash))
                break;                  /* damaged: the songs before it */
            song[songs].hash = hash;
            song[songs++].off = p;
        }
        rest_n = songs == ITDBNAME_SONGS ? n - i : 0;
        rest_off = p;
        rest_end = end;
        idx_len = db_len;
        return true;
    }
    return false;
}

static bool find(const char *path, uint32_t what, char *buf, size_t size)
{
    uint32_t hash = 2166136261u, i, p, tl;
    const char *c;

    for (c = path; *c; c++)
        hash = mix(hash, (unsigned char)*c);
    for (int again = 0; again < 2; again++)
    {
        bool stale = false;

        if ((again || idx_len != db_len) && !index_songs())
            return false;
        for (i = 0; i < songs; i++)
        {
            struct text t = { 0, 0, true };
            bool hit = false;

            if (song[i].hash != hash)
                continue;
            if (song_at(song[i].off, rest_end, &tl, path, what, &hit, &t,
                        NULL) && hit)
                return t.len && copy_title(t.off, t.len, t.wide, buf, size);
            stale = true;               /* another database, same length */
        }
        for (i = 0, p = rest_off; i < rest_n; i++, p += tl)
        {
            struct text t = { 0, 0, true };
            bool hit = false;

            if (!song_at(p, rest_end, &tl, path, what, &hit, &t, NULL))
                break;
            if (hit)
                return t.len && copy_title(t.off, t.len, t.wide, buf, size);
        }
        if (!stale)
            break;
    }
    return false;
}

/* The path as the song database has it (no volume), or NULL: not synced */
static const char *synced(const char *path)
{
    static const char dir[] = "/IPOD_CONTROL/MUSIC/";
    const char *p = path;
    int i;

    if (p[0] == '/' && p[1] == '<')
    {
        while (*p && *p != '>')
            p++;
        if (*p++ != '>')
            return NULL;
    }
    for (i = 0; dir[i]; i++)
        if (fold((unsigned char)p[i]) != dir[i])
            return NULL;
    return p;
}

bool itdb_song_text(const char *path, enum itdb_text what, char *buf,
                    size_t size)
{
    bool ok = false;
    off_t len;

    if (!path || size < 2 || !(path = synced(path)))
        return false;
    LOCK();
    db_fd = open(ITDBNAME_DB, O_RDONLY);
    if (db_fd >= 0)
    {
        len = lseek(db_fd, 0, SEEK_END);
        win_len = 0;
        db_len = len > 0 && len < 0x7fffffff ? (uint32_t)len : 0;
        ok = find(path, what, buf, size);
        close(db_fd);
    }
    UNLOCK();
    if (!ok)
        buf[0] = 0;
    return ok;
}

bool itdb_name_is_file(const char *path, const char *title)
{
    const char *b, *dot;
    size_t n;

    if (!(path = synced(path)))
        return false;
    b = strrchr(path, '/') + 1;
    dot = strrchr(b, '.');
    n = dot ? (size_t)(dot - b) : strlen(b);
    return strlen(title) == n && !strncmp(title, b, n);
}
