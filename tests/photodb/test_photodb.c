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
/* The synced photos' database read into its index (photodb_core.c): a
 * database made here, albums out of order, names in both encodings, and
 * broken files. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ipodui/photodb_core.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", \
    __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static unsigned char db[4 << 20], out[4 << 20];
static uint32_t n, o;
static long calls;

static void p32(uint32_t at, uint32_t v)
{
    db[at] = v; db[at + 1] = v >> 8; db[at + 2] = v >> 16; db[at + 3] = v >> 24;
}
static uint32_t open_rec(const char *t, int head)
{
    uint32_t at = n;
    memcpy(db + n, t, 4);
    p32(n + 4, head);
    n += head;
    return at;
}
static void close_rec(uint32_t at) { p32(at + 8, n - at); }

static void str(int type, const char *s, int len, int enc)
{
    uint32_t at = open_rec("mhod", 24);
    db[at + 12] = type;
    p32(n, len); db[n + 4] = enc; n += 12;
    memcpy(db + n, s, len);
    n += (len + 3) & ~3;
    close_rec(at);
}
static void name16(int type, const char *s)
{
    char b[200]; int i;
    for (i = 0; s[i]; i++) { b[2 * i] = s[i]; b[2 * i + 1] = 0; }
    str(type, b, 2 * i, 2);
}
static void picture(int format, uint32_t off, uint32_t size, int file)
{
    char name[40];
    uint32_t od = open_rec("mhod", 24), ni = open_rec("mhni", 76);
    db[od + 12] = 2;
    p32(ni + 12, 1); p32(ni + 16, format); p32(ni + 20, off);
    p32(ni + 24, size);
    snprintf(name, sizeof(name), ":Thumbs:F%d_%d.ithmb", format, file);
    name16(3, name);
    close_rec(ni); close_rec(od);
}
static void photo(uint32_t id, uint32_t i, int file)
{
    uint32_t ii = open_rec("mhii", 152);
    p32(ii + 12, 3); p32(ii + 16, id);
    picture(1019, i * 691200, 691200, 1);
    if (file)
        picture(1024, i * 153600, 153600, file);
    picture(1036, i * 4100, 4100, 1);
    close_rec(ii);
}
static void make(const uint32_t *ids, int count, int nofull)
{
    uint32_t fd, sd, l, ba;
    int i, a;

    memset(db, 0, sizeof(db));
    n = o = 0;
    fd = open_rec("mhfd", 132);
    sd = open_rec("mhsd", 96); db[sd + 12] = 1;
    l = open_rec("mhli", 92); p32(l + 8, count);
    for (i = 0; i < count; i++)
        photo(ids[i], i, i == nofull ? 0 : 1 + i / 100);
    close_rec(sd);
    sd = open_rec("mhsd", 96); db[sd + 12] = 2;
    l = open_rec("mhla", 92); p32(l + 8, 4);
    for (a = 0; a < 4; a++)
    {
        ba = open_rec("mhba", 148);
        db[ba + 30] = a == 0 ? 1 : 2;
        if (a == 1)                     /* Кіт and a face, UTF-16 */
            str(1, "\x1a\x04\x56\x04\x42\x04\x3d\xd8\x00\xde", 10, 2);
        else if (a == 2)                /* 33 letters of two bytes */
            str(1, "\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96"
                "\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96"
                "\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96"
                "\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96"
                "\xd0\x96\xd0\x96\xd0\x96\xd0\x96\xd0\x96", 66, 1);
        else
            name16(1, a ? "Empty" : "Library");
        for (i = count - 1; i >= 0 && a < 3; i -= a + 1)
        {
            uint32_t ia = open_rec("mhia", 40);
            p32(ia + 16, ids[i]);
            close_rec(ia);
        }
        if (a == 3)                     /* of a photo that isn't there */
        {
            uint32_t ia = open_rec("mhia", 40);
            p32(ia + 16, 999999);
            close_rec(ia);
        }
        close_rec(ba);
    }
    close_rec(sd);
    close_rec(fd);
}

static bool rd(void *c, uint32_t pos, void *b, uint32_t len)
{
    (void)c; calls++;
    if (pos > n || len > n - pos)
        return false;
    memcpy(b, db + pos, len);
    return true;
}
static bool wr(void *c, const void *b, uint32_t len)
{
    (void)c;
    if (o + len > sizeof(out))
        return false;
    memcpy(out + o, b, len);
    o += len;
    return true;
}
static const struct pdb_io io = { NULL, rd, wr };
static uint32_t work[16 * 3000 / 4];

static struct pdb_album *album(int i)
{
    return (struct pdb_album *)(out + sizeof(struct pdb_head)) + i;
}

int main(void)
{
    static const uint32_t few[] = { 100, 101, 102, 103, 104 };
    static const uint32_t mixed[] = { 300, 7, 200, 150, 9 };
    static uint32_t many[3000];
    struct pdb_head *h = (struct pdb_head *)out;
    struct pdb_photo *p;
    uint32_t i, whole;
    int rc;

    make(few, 5, -1);
    rc = pdb_build(&io, n, 77, work, sizeof(work));
    CHECK(rc == 5, "photos %d", rc);
    CHECK(h->magic == PDB_MAGIC && h->size == n && h->stamp == 77, "head");
    CHECK(h->albums == 3 && h->photos == 5 + 3 + 2, "albums %u photos %u",
          h->albums, h->photos);
    CHECK(album(0)->name[0] == 0 && album(0)->count == 5, "the library");
    CHECK(!strcmp(album(1)->name, "\xd0\x9a\xd1\x96\xd1\x82\xf0\x9f\x98\x80"),
          "UTF-16: %s", album(1)->name);
    CHECK(strlen(album(2)->name) == 62, "cut at a character: %d",
          (int)strlen(album(2)->name));
    CHECK(album(1)->first == 5 && album(1)->count == 3
          && album(2)->first == 8 && album(2)->count == 2, "where");
    p = (struct pdb_photo *)album(3);
    CHECK(p[0].full == 4 * 153600 && p[0].thumb == 4 * 4100
          && p[0].full_file == 1 && p[0].thumb_file == 1, "the last first");
    CHECK(p[6].full == 2 * 153600, "the second album's second");
    CHECK(o == sizeof(*h) + 3 * sizeof(struct pdb_album) + 10 * sizeof(*p),
          "length %u", o);

    make(mixed, 5, 1);                  /* out of order; one has no picture */
    rc = pdb_build(&io, n, 0, work, sizeof(work));
    CHECK(rc == 4 && h->albums == 3, "mixed %d %u", rc, h->albums);
    p = (struct pdb_photo *)album(h->albums);
    CHECK(p[0].full == 4 * 153600 && p[1].full == 3 * 153600
          && p[2].full == 2 * 153600 && p[3].full == 0, "mixed order");

    for (i = 0; i < 3000; i++)
        many[i] = 100 + i;
    make(many, 3000, -1);
    calls = 0;
    rc = pdb_build(&io, n, 0, work, sizeof(work));
    CHECK(rc == 3000 && h->photos == 3000 + 1500 + 1000, "many %d", rc);
    CHECK(calls < 3000 * 30, "reads %ld", calls);
    p = (struct pdb_photo *)album(h->albums);
    CHECK(p[0].full_file == 30, "file %d", p[0].full_file);
    o = 0;
    rc = pdb_build(&io, n, 0, work, 16 * 100);
    CHECK(rc == 100 && h->photos == 100 + 50 + 33, "little room %d %u", rc,
          h->photos);

    /* cut anywhere, or with a byte changed: an answer, no crash, no end
     * of time */
    make(few, 5, -1);
    whole = n;
    for (i = 0; i < whole; i += 3)
    {
        o = 0;
        n = i;
        rc = pdb_build(&io, n, 0, work, sizeof(work));
        CHECK(rc <= 5, "cut at %u: %d", i, rc);
    }
    n = whole;
    srand(1);
    for (i = 0; i < 20000; i++)
    {
        uint32_t at = rand() % n;
        unsigned char was = db[at];

        db[at] = rand();
        o = 0;
        calls = 0;
        rc = pdb_build(&io, n, 0, work, sizeof(work));
        CHECK(calls < 5000, "byte %u: %ld reads", at, calls);
        db[at] = was;
    }
    printf("photodb: %s\n", fails ? "FAIL" : "ok");
    return fails != 0;
}
