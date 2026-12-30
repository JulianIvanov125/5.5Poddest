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
#include <stdio.h>
#ifdef ITDBNAME_HOST                    /* tests/itdbname: plain POSIX */
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#define make_dir(d) mkdir(d, 0777)
#define LOCK()
#define UNLOCK()
#define yield() do { } while (0)
#else
#include "config.h"
#include "kernel.h"
#include "file.h"
#include "dir.h"
#define make_dir(d) mkdir(d)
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

/* -- playlists ------------------------------------------------------------ */

#ifndef ITDBNAME_DIR
#define ITDBNAME_DIR "/iPod_Control/iTunes"
#endif
#define PL_VERSION  1                   /* of the files' form */
#define PL_OUT      4096                /* write buffer */
#define PL_VIDEO    0x62                /* film, music video, TV show */

struct pl_song { uint32_t id, off; };
static struct {
    struct pl_song *s;                  /* by id */
    uint32_t n;
    char *out;
    uint32_t used;
    int fd;
    bool (*go)(void);
} pl;

static uint32_t db_time(void)
{
#ifdef ITDBNAME_HOST
    struct stat st;
    return stat(ITDBNAME_DB, &st) ? 0 : (uint32_t)st.st_mtime;
#else
    DIR *d = opendir(ITDBNAME_DIR);
    struct dirent *e;
    uint32_t t = 0;

    if (!d)
        return 0;
    while ((e = readdir(d)))
        if (!strcasecmp(e->d_name, "iTunesDB"))
        {
            t = (uint32_t)dir_get_info(d, e).mtime;
            break;
        }
    closedir(d);
    return t;
#endif
}

static bool pl_ours(const char *name)
{
    size_t n = strlen(name), x = sizeof(ITDB_PL_EXT) - 1;
    return n > x && !strcasecmp(name + n - x, ITDB_PL_EXT);
}

/* The last call's files go: one at a time, no removal under a readdir */
static bool pl_clear(const char *dir)
{
    char path[320];
    struct dirent *e;

    for (;;)
    {
        DIR *d = opendir(dir);
        if (!d)
            return false;
        while ((e = readdir(d)) && !pl_ours(e->d_name))
            ;
        if (e)
            snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        closedir(d);
        if (!e)
            return true;
        if (remove(path) < 0)
            return false;
    }
}

/* Playlist title -> file name, cut at a whole character */
static void pl_encode(const char *t, char *o, size_t size)
{
    size_t n = 0;

    for (const char *p = t; *p; )
    {
        unsigned char c = *p;
        int len = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;

        if (c < 32 || strchr("\\/:*?\"<>|%", c)
            || ((c == '.' || c == ' ') && p == t))
        {
            if (n + 3 >= size)
                break;
            snprintf(o + n, 4, "%%%02X", c);
            n += 3;
            p++;
            continue;
        }
        if (n + len >= size)
            break;
        memcpy(o + n, p, len);
        n += len;
        p += len;
    }
    o[n] = 0;
}

static int hexval(int c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 55 : -1;
}

bool itdb_pl_label(const char *file, char *buf, size_t size)
{
    const char *end = file + strlen(file) - (sizeof(ITDB_PL_EXT) - 1);
    size_t n = 0;

    if (!size || !pl_ours(file))
        return false;
    while (file < end && n + 1 < size)
    {
        int h, l;
        if (*file == '%' && end - file > 2 && (h = hexval(file[1])) >= 0
            && (l = hexval(file[2])) >= 0)
        {
            buf[n++] = h << 4 | l;
            file += 3;
        }
        else
            buf[n++] = *file++;
    }
    buf[n] = 0;
    return true;
}

static bool pl_flush(void)
{
    bool ok = !pl.used || write(pl.fd, pl.out, pl.used) == (ssize_t)pl.used;
    pl.used = 0;
    return ok;
}

/* The text 'what' of the chunks from q on (n of them, up to end) */
static bool text_of(uint32_t q, uint32_t end, uint32_t n, uint32_t what,
                    char *buf, size_t size)
{
    uint32_t ol, ot;

    for (; n && chunk(q, end, "mhod", &ol, &ot) && ot >= ol
           && ot <= end - q; n--, q += ot)
    {
        const uint8_t *m = ot >= 40 ? at(q, 40) : NULL;
        if (m && rd32(m + 12) == what && rd32(m + 28) <= ot - 40)
            return copy_title(q + 40, rd32(m + 28), rd32(m + 24) != 2, buf,
                              size);
    }
    return false;
}

/* The songs of the list at sd by id; false: damaged, stopped, no room */
static bool pl_songs(uint32_t sd, void *(*alloc)(size_t))
{
    uint32_t hl, tl, sl, st, n, i, p, end;
    const uint8_t *h;
    char *blk;

    if (!chunk(sd, db_len, "mhsd", &sl, &st) || !chunk(sd + sl, sd + st,
                                                       "mhlt", &hl, &n)
        || n > db_len / 0x9c || !(blk = alloc(PL_OUT + n * sizeof(*pl.s))))
        return false;
    pl.out = blk;
    pl.s = (struct pl_song *)(blk + PL_OUT);
    end = sd + st;
    for (i = 0, p = sd + sl + hl; i < n; i++, p += tl)
    {
        struct pl_song x;
        uint32_t k;

        if (!chunk(p, end, "mhit", &hl, &tl) || tl < hl || tl > end - p
            || !(h = at(p, 20)) || !pl.go())
            return false;
        x.id = rd32(h + 16);
        x.off = p;
        /* iTunes writes them by id: nothing moves */
        for (k = pl.n++; k && pl.s[k - 1].id > x.id; k--)
            pl.s[k] = pl.s[k - 1];
        pl.s[k] = x;
    }
    return true;
}

/* The path of song 'id'; false: a video, or not there */
static bool pl_path(uint32_t id, char *buf, size_t size)
{
    uint32_t lo = 0, hi = pl.n, hl, tl;
    const uint8_t *h;

    while (lo < hi)
    {
        uint32_t m = (lo + hi) / 2;
        if (pl.s[m].id < id)
            lo = m + 1;
        else
            hi = m;
    }
    if (lo == pl.n || pl.s[lo].id != id
        || !chunk(lo = pl.s[lo].off, db_len, "mhit", &hl, &tl)
        || !(h = at(lo, hl >= 0xd4 ? 0xd4 : 16))
        || (hl >= 0xd4 && (rd32(h + 0xd0) & PL_VIDEO)))
        return false;
    if (!text_of(lo + hl, lo + tl, rd32(h + 12), 2, buf, size)
        || buf[0] != ':')
        return false;
    for (; *buf; buf++)
        if (*buf == ':')
            *buf = '/';
        else if (*buf == '\n' || *buf == '\r')
            return false;
    return true;
}

/* One playlist's file. 1 written, 0 nothing to write, -1 failed */
static int pl_write(uint32_t p, uint32_t end, uint32_t hl, const char *dir)
{
    char title[200], name[150], path[320], song_path[260];
    const uint8_t *h = hl >= 44 ? at(p, 44) : NULL;
    uint32_t nm, n, il, it;
    int ok = 1;

    if (!h || h[20] || h[42])           /* the master list, podcasts */
        return 0;
    nm = rd32(h + 12);
    n = rd32(h + 16);
    p += hl;
    if (!text_of(p, end, nm, 1, title, sizeof(title)))
        return 0;
    for (; nm; nm--, p += it)
        if (!chunk(p, end, "mhod", &il, &it) || it < il || it > end - p)
            return 0;
    pl_encode(title, name, sizeof(name));
    pl.fd = -1;
    for (; n && ok > 0; n--, p += it)
    {
        size_t len;

        if (!chunk(p, end, "mhip", &il, &it) || it < il || it > end - p
            || il < 28 || !(h = at(p, 28)))
            break;                      /* damaged: the songs before it */
        if (!pl.go())
            ok = -1;
        else if (!pl_path(rd32(h + 24), song_path, sizeof(song_path)))
            continue;
        if (ok > 0 && pl.fd < 0)
        {
            /* two lists of one name: "Name", "Name (2)" */
            for (int k = 1; k < 100; k++)
            {
                char no[8] = "";
                int fd;
                if (k > 1)
                    snprintf(no, sizeof(no), " (%d)", k);
                snprintf(path, sizeof(path), "%s/%s%s" ITDB_PL_EXT, dir,
                         name, no);
                if ((fd = open(path, O_RDONLY)) < 0)
                    break;
                close(fd);
            }
            pl.fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
            pl.used = 0;
            if (pl.fd < 0)
                return -1;
        }
        len = strlen(song_path);
        song_path[len++] = '\n';
        if (ok > 0 && pl.used + len > PL_OUT && !pl_flush())
            ok = -1;
        if (ok > 0)
        {
            memcpy(pl.out + pl.used, song_path, len);
            pl.used += len;
        }
    }
    if (pl.fd < 0)
        return ok < 0 ? -1 : 0;
    if (ok > 0 && !pl_flush())
        ok = -1;
    if (close(pl.fd) < 0)
        ok = -1;
    return ok;
}

static int pl_build(const char *dir, void *(*alloc)(size_t))
{
    uint32_t hl, tl, sd, sl, st, songs_at = 0, lists_at = 0, p, n, end;
    int made = 0, rc;

    if (!chunk(0, db_len, "mhbd", &hl, &tl) || tl > db_len)
        return ITDB_PL_FAILED;
    for (sd = hl; chunk(sd, db_len, "mhsd", &sl, &st); sd += st)
    {
        const uint8_t *h = at(sd, 16);
        uint32_t type;

        if (!h || st < sl || st < 12 || st > db_len - sd)
            return ITDB_PL_FAILED;
        type = rd32(h + 12);
        if (type == 1)
            songs_at = sd;
        else if (type == 2 || (type == 3 && !lists_at))
            lists_at = sd;              /* 3: the same, podcasts grouped */
    }
    if (!songs_at || !pl_songs(songs_at, alloc) || !pl_clear(dir))
        return ITDB_PL_FAILED;
    if (!lists_at)
        return 0;
    if (!chunk(lists_at, db_len, "mhsd", &sl, &st)
        || !chunk(lists_at + sl, end = lists_at + st, "mhlp", &hl, &n))
        return ITDB_PL_FAILED;
    for (p = lists_at + sl + hl; n; n--, p += tl)
    {
        if (!chunk(p, end, "mhyp", &hl, &tl) || tl < hl || tl > end - p)
            break;                      /* damaged: the lists before it */
        if ((rc = pl_write(p, p + tl, hl, dir)) < 0)
            return ITDB_PL_FAILED;
        made += rc;
    }
    return made;
}

int itdb_playlists(const char *dir, void *(*alloc)(size_t), bool (*go)(void))
{
    uint32_t want[4] = { 0x6c705449, PL_VERSION, 0, 0 }, have[4];
    char stamp[128];
    int rc = ITDB_PL_SAME, fd;
    off_t len;

    LOCK();
    snprintf(stamp, sizeof(stamp), "%s/stamp", dir);
    db_fd = open(ITDBNAME_DB, O_RDONLY);
    len = db_fd >= 0 ? lseek(db_fd, 0, SEEK_END) : 0;
    db_len = len > 0 && len < 0x7fffffff ? (uint32_t)len : 0;
    win_len = 0;
    if (db_len)
    {
        want[2] = db_len;
        want[3] = db_time();
        fd = open(stamp, O_RDONLY);
        if (fd < 0 || read(fd, have, sizeof(have)) != (ssize_t)sizeof(have)
            || memcmp(have, want, sizeof(have)))
            rc = ITDB_PL_FAILED;
        if (fd >= 0)
            close(fd);
    }
    if (rc == ITDB_PL_FAILED)
    {
        make_dir(dir);
        memset(&pl, 0, sizeof(pl));
        pl.go = go;
        remove(stamp);                  /* cut short: anew next time */
        rc = pl_build(dir, alloc);
        if (rc >= 0)
        {
            fd = open(stamp, O_WRONLY | O_CREAT | O_TRUNC, 0666);
            if (fd < 0 || write(fd, want, sizeof(want))
                          != (ssize_t)sizeof(want))
                rc = ITDB_PL_FAILED;
            if (fd >= 0)
                close(fd);
        }
    }
    if (db_fd >= 0)
        close(db_fd);
    UNLOCK();
    return rc;
}
