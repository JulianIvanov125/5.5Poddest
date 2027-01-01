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
/* The synced photos' database (photodb_core.h). No firmware calls: the
 * host test (tests/photodb) builds this file as it is. */
#include <string.h>
#include "ipodui/photodb_core.h"

struct known {                          /* a photo, by its number */
    uint32_t id;
    struct pdb_photo p;
};

typedef char pdb_known_size[sizeof(struct known) == 16 ? 1 : -1];
typedef char pdb_photo_size[sizeof(struct pdb_photo) == 12 ? 1 : -1];
typedef char pdb_album_size[sizeof(struct pdb_album) == 72 ? 1 : -1];

struct rec {                            /* a record: its parts are in */
    uint32_t body, end;                 /* body..end */
    uint32_t count;                     /* +8: its length, or how many */
    unsigned char h[40];
};

static uint32_t le32(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static unsigned le16(const unsigned char *p)
{
    return p[0] | p[1] << 8;
}

/* The record at 'pos', inside what ends at 'end'. A list's +8 is its
 * number of entries: it goes on to 'end'. */
static bool rec_at(const struct pdb_io *io, uint32_t pos, uint32_t end,
                   struct rec *r)
{
    uint32_t left = pos < end ? end - pos : 0, head;
    uint32_t n = left < sizeof(r->h) ? left : sizeof(r->h);

    memset(r->h, 0, sizeof(r->h));
    if (left < 12 || !io->read(io->ctx, pos, r->h, n))
        return false;
    head = le32(r->h + 4);
    r->count = le32(r->h + 8);
    if (memcmp(r->h, "mh", 2) || head < 12 || head > left)
        return false;
    r->body = pos + head;
    r->end = end;
    if (memcmp(r->h, "mhl", 3))
    {
        if (r->count < head || r->count > left)
            return false;
        r->end = pos + r->count;
    }
    return true;
}

static bool is(const struct rec *r, const char *name)
{
    return !memcmp(r->h, name, 4);
}

/* One character as UTF-8; the bytes it took, 0: no room */
static int put(char *out, int room, uint32_t c)
{
    int n = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4, i;

    if (n > room)
        return 0;
    if (n == 1)
        out[0] = c;
    else
    {
        for (i = n - 1; i > 0; i--, c >>= 6)
            out[i] = 0x80 | (c & 0x3f);
        out[0] = (0xf00 >> n) | c;
    }
    return n;
}

/* A text record's text, cut at a whole character */
static void text(const struct pdb_io *io, uint32_t pos, uint32_t end,
                 char *out, int size)
{
    unsigned char b[2 * PDB_NAME_MAX];
    struct rec r;
    uint32_t len;
    int i, n = 0, k;

    out[0] = '\0';
    if (!rec_at(io, pos, end, &r) || !is(&r, "mhod") || r.end - pos < 36)
        return;
    len = le32(r.h + 24);
    if (len > r.end - pos - 36)
        len = r.end - pos - 36;
    if (len > sizeof(b))
        len = sizeof(b);
    if (!io->read(io->ctx, pos + 36, b, len))
        return;
    if (r.h[28] == 2)                   /* UTF-16 */
    {
        for (i = 0; i + 1 < (int)len; i += 2)
        {
            uint32_t c = le16(b + i);

            if (c >= 0xd800 && c < 0xdc00 && i + 3 < (int)len
                && (le16(b + i + 2) & 0xfc00) == 0xdc00)
            {
                i += 2;
                c = 0x10000 + ((c - 0xd800) << 10) + (le16(b + i) & 0x3ff);
            }
            else if (c >= 0xd800 && c < 0xe000)
                c = 0xfffd;
            k = c ? put(out + n, size - 1 - n, c) : 0;
            if (!k)
                break;
            n += k;
        }
    }
    else
    {
        n = (int)len < size - 1 ? (int)len : size - 1;
        memcpy(out, b, n);
        if (n < (int)len)               /* not in the middle of one */
            while (n > 0 && (b[n] & 0xc0) == 0x80)
                n--;
    }
    out[n] = '\0';
}

/* ":Thumbs:F1024_1.ithmb": the 1 */
static int file_number(const char *name)
{
    const char *p = strrchr(name, '_');
    int n = 0;

    for (p = p ? p + 1 : ""; *p >= '0' && *p <= '9' && n < 1000; p++)
        n = n * 10 + *p - '0';
    return n < 256 ? n : 0;
}

/* A photo's pictures, in the formats shown here */
static bool photo_read(const struct pdb_io *io, const struct rec *ii,
                       struct known *k)
{
    struct rec od, ni;
    uint32_t pos, size;
    char name[48];
    int format;

    memset(k, 0, sizeof(*k));
    k->id = le32(ii->h + 16);
    for (pos = ii->body; rec_at(io, pos, ii->end, &od); pos = od.end)
    {
        if (!is(&od, "mhod") || le16(od.h + 12) != 2
            || !rec_at(io, od.body, od.end, &ni) || !is(&ni, "mhni"))
            continue;
        format = le32(ni.h + 16);
        size = le32(ni.h + 24);
        if (format == PDB_THUMB && size == PDB_THUMB_W * PDB_THUMB_H * 2)
        {
            text(io, ni.body, ni.end, name, sizeof(name));
            k->p.thumb_file = file_number(name);
            k->p.thumb = le32(ni.h + 20);
        }
        else if (format == PDB_FULL && size == PDB_FULL_W * PDB_FULL_H * 2)
        {
            text(io, ni.body, ni.end, name, sizeof(name));
            k->p.full_file = file_number(name);
            k->p.full = le32(ni.h + 20);
        }
    }
    return k->p.full_file != 0;
}

static void sort(struct known *k, int n)
{
    struct known t;
    int gap, i, j;

    for (gap = n / 2; gap > 0; gap /= 2)
        for (i = gap; i < n; i++)
        {
            t = k[i];
            for (j = i; j >= gap && k[j - gap].id > t.id; j -= gap)
                k[j] = k[j - gap];
            k[j] = t;
        }
}

static const struct known *find(const struct known *k, int n, uint32_t id)
{
    int lo = 0, hi = n - 1;

    while (lo <= hi)
    {
        int mid = (lo + hi) / 2;

        if (k[mid].id == id)
            return &k[mid];
        if (k[mid].id < id)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return NULL;
}

/* The database's part of that type (1: the photos, 2: the albums), at its
 * list's first entry */
static bool part(const struct pdb_io *io, uint32_t size, unsigned type,
                 const char *list, struct rec *l)
{
    struct rec f, d;
    uint32_t pos;

    if (!rec_at(io, 0, size, &f) || !is(&f, "mhfd"))
        return false;
    for (pos = f.body; rec_at(io, pos, size, &d); pos = d.end)
        if (is(&d, "mhsd") && le16(d.h + 12) == type)
            return rec_at(io, d.body, d.end, l) && is(l, list);
    return false;
}

/* An album's photos: counted, or written */
static int album_photos(const struct pdb_io *io, const struct rec *ba,
                        const struct known *k, int n, bool write)
{
    const struct known *p;
    struct rec r;
    uint32_t pos;
    int count = 0;

    for (pos = ba->body; rec_at(io, pos, ba->end, &r); pos = r.end)
        if (is(&r, "mhia") && (p = find(k, n, le32(r.h + 16))) != NULL)
        {
            if (write && !io->write(io->ctx, &p->p, sizeof(p->p)))
                return -1;
            count++;
        }
    return count;
}

int pdb_build(const struct pdb_io *io, uint32_t size, uint32_t stamp,
              void *work, uint32_t work_size)
{
    struct known *k = work;
    int max = work_size / sizeof(*k), n = 0, pass, c;
    struct pdb_head head;
    struct pdb_album a;
    struct rec l, r, t;
    uint32_t pos, tpos, i;
    bool sorted = true, albums;

    if (!part(io, size, 1, "mhli", &l))
        return -1;
    for (pos = l.body, i = 0; i < l.count && n < max
                              && rec_at(io, pos, l.end, &r); i++, pos = r.end)
        if (is(&r, "mhii") && photo_read(io, &r, &k[n]))
        {
            sorted = sorted && (n == 0 || k[n - 1].id < k[n].id);
            n++;
        }
    if (!sorted)
        sort(k, n);

    memset(&head, 0, sizeof(head));
    head.magic = PDB_MAGIC;
    head.size = size;
    head.stamp = stamp;
    albums = part(io, size, 2, "mhla", &l);
    /* count them; the albums' names; their photos */
    for (pass = 0; pass < 3; pass++)
    {
        uint32_t seen = 0, first = 0;

        if (pass == 1 && !io->write(io->ctx, &head, sizeof(head)))
            return -2;
        for (pos = l.body, i = 0; albums && i < l.count
                                  && seen < PDB_ALBUMS_MAX
                                  && rec_at(io, pos, l.end, &r);
             i++, pos = r.end)
        {
            if (!is(&r, "mhba")
                || (c = album_photos(io, &r, k, n, false)) == 0)
                continue;
            seen++;
            if (pass == 1)
            {
                memset(&a, 0, sizeof(a));
                if (r.h[30] != 1)       /* 1: all the photos */
                    for (tpos = r.body; rec_at(io, tpos, r.end, &t)
                                        && is(&t, "mhod"); tpos = t.end)
                        if (le16(t.h + 12) == 1)
                        {
                            text(io, tpos, r.end, a.name, sizeof(a.name));
                            break;
                        }
                a.first = first;
                a.count = c;
                if (!io->write(io->ctx, &a, sizeof(a)))
                    return -2;
            }
            else if (pass == 2 && album_photos(io, &r, k, n, true) != c)
                return -2;
            first += c;
        }
        if (pass == 0)
        {
            head.albums = seen;
            head.photos = first;
        }
    }
    return n;
}
