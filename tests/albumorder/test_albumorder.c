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

/* Host test: album lists by title, artist and year with their counts and
 * keys (library.c albums_sort()), Continue Watching (LIB_VCONTINUE), and
 * the hours of Night Mode (night.h). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "config.h"
#include "tagcache.h"
#include "ipodui/library.h"
#include "ipodui/night.h"
#include "fake_tagcache.h"

/* not under test */
void test_trace(const char *f, ...) { (void)f; }
void *ui_strip_claim(int o, bool *k) { (void)o; (void)k; return NULL; }
int ui_strip_new_owner(void) { return 1; }
void ui_strip_put(void) {}
int vixpass_run(void *m, size_t n, bool (*stop)(void))
{
    (void)m; (void)n; (void)stop;
    return LIB_PRE_DONE;
}

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL %d: ", __LINE__); \
    printf(__VA_ARGS__); puts(""); } } while (0)

#define N 6000
static struct fake_entry e[N];
static char str[N][4][24];
static int year[N];

struct row { int id, songs; uint64_t key; };
static struct row by_title[N], now[N];

static int rows(struct row *r, const struct lib_filter *f)
{
    int v = lib_open(LIB_ALBUMS, f), n = lib_count(v), i;

    CHECK(v > 0, "no view");
    for (i = 0; i < n; i++)
        r[i] = (struct row) { lib_id(v, i), lib_child_count(v, i),
                              lib_art_key(v, i) };
    lib_close(v);
    return n;
}

static int yr(int id) { return year[id] ? year[id] : 99999; }

/* the same rows as by title, in the order 'by_artist' then year, title */
static void ordered(int n, bool by_artist)
{
    int i, k;

    for (i = 0; i < n; i++)
    {
        for (k = 0; k < n && by_title[k].id != now[i].id; k++)
            ;
        CHECK(k < n && !memcmp(&by_title[k], &now[i], sizeof(now[i])),
              "row %d: another count or key", i);
        by_title[k].songs = -5;                 /* each once */
        if (i > 0)
        {
            int a = now[i - 1].id, b = now[i].id;
            int c = by_artist ? strcmp(e[a].artist, e[b].artist) : 0;

            if (!c)
                c = yr(a) - yr(b);
            if (!c)
                c = strcmp(e[a].album, e[b].album);
            CHECK(c < 0, "row %d: %s %d %s before %s %d %s", i, e[a].artist,
                  year[a], e[a].album, e[b].artist, year[b], e[b].album);
        }
    }
}

static void test_albums(void)
{
    struct lib_filter f = LIB_FILTER_ANY;
    int i, n, m;

    memset(e, 0, sizeof(e));
    for (i = 0; i < N; i++)
    {
        int al = i / 3;                         /* 2000 albums of 3 songs */

        snprintf(str[i][0], 24, "Song %04d", i);
        /* long names alike at the start: the key's prefix is equal */
        snprintf(str[i][1], 24, "Orchestra %02d", al * 7 % 90);
        snprintf(str[i][2], 24, "Album %04d", al * 37 % 2000);
        snprintf(str[i][3], 24, "/m/%04d.m4a", i);
        e[i].title = str[i][0];
        e[i].artist = str[i][1];
        e[i].album = str[i][2];
        e[i].path = str[i][3];
        year[i] = al % 11 ? 1950 + al * 13 % 70 : 0;
    }
    fake_db_load(e, N);
    for (i = 0; i < N; i++)
        fake_db_set_stat(i, tag_year, year[i]);

    n = rows(by_title, NULL);
    CHECK(n == 2000, "%d albums", n);
    for (i = 1; i < 3; i++)
    {
        int gen = lib_generation();

        lib_set_album_order(i);
        CHECK(lib_generation() != gen, "an open list does not reopen");
        lib_set_album_order(i);
        CHECK(lib_generation() == gen + 1, "the same order again reopens");
        m = rows(now, NULL);
        CHECK(m == n, "%d rows", m);
        ordered(n, i == LIB_ALBUMS_BY_ARTIST);
        lib_set_album_order(LIB_ALBUMS_BY_TITLE);
        CHECK(rows(by_title, NULL) == n, "rows by title again");
    }
    /* an artist's own albums: by year in both */
    f.artist = by_title[5].id;
    n = rows(by_title, &f);
    lib_set_album_order(LIB_ALBUMS_BY_ARTIST);
    m = rows(now, &f);
    CHECK(n > 10 && m == n, "%d, %d albums of an artist", n, m);
    ordered(n, false);
    /* no memory for the sort: the list, by title */
    lib_set_album_order(LIB_ALBUMS_BY_TITLE);
}

static void test_continue(void)
{
    static const struct { const char *t; long len, at, last; int fl; } v[] = {
        { "Fresh", 6000000, 0, 0, TAGCACHE_UI_VIDEO },
        { "Older", 6000000, 3000000, 5, TAGCACHE_UI_VIDEO },
        { "Newer", 6000000, 60000, 9, TAGCACHE_UI_VIDEO },
        { "A minute less", 6000000, 59999, 10, TAGCACHE_UI_VIDEO },
        { "Credits", 6000000, 5700000, 11, TAGCACHE_UI_VIDEO },
        { "Episode", 1500000, 700000, 7, TAGCACHE_UI_VIDEO | TAGCACHE_UI_TV },
        { "Clip", 200000, 100000, 12, TAGCACHE_UI_VIDEO },
        { "Song", 6000000, 3000000, 13, 0 },
    };
    static const char *const want[] = { "Newer", "Episode", "Older" };
    int i, h, n = sizeof(v) / sizeof(v[0]);
    char buf[40];

    memset(e, 0, sizeof(e));
    for (i = 0; i < n; i++)
    {
        e[i].title = v[i].t;
        e[i].album = i == 5 ? "The Show" : "Film";
        e[i].artist = "A";
        e[i].path = v[i].t;
        e[i].length = v[i].len;
        e[i].lastelapsed = v[i].at;
    }
    fake_db_load(e, n);
    for (i = 0; i < n; i++)
    {
        fake_db_set_stat(i, tag_lastplayed, v[i].last);
        fake_db_set_flags(i, v[i].fl);
    }
    h = lib_open(LIB_VCONTINUE, NULL);
    CHECK(lib_count(h) == 3, "%d to continue", lib_count(h));
    for (i = 0; i < 3 && i < lib_count(h); i++)
        CHECK(!strcmp(lib_label(h, i, buf, sizeof(buf)), want[i]),
              "row %d: %s", i, buf);
    CHECK(!strcmp(lib_sublabel(h, 1, buf, sizeof(buf)), "The Show"),
          "the show: %s", buf);
    CHECK(!*lib_sublabel(h, 0, buf, sizeof(buf)), "a film's: %s", buf);
    CHECK(lib_minutes_left(h, 0) == 99 && lib_minutes_left(h, 1) == 14
          && lib_minutes_left(h, 2) == 50, "minutes %d %d %d",
          lib_minutes_left(h, 0), lib_minutes_left(h, 1),
          lib_minutes_left(h, 2));
    CHECK(lib_part_way(h, 0) && lib_part_way(h, 2) && !lib_part_way(h, 9),
          "part-way");
    lib_close(h);
}

static void test_night(void)
{
    CHECK(ui_night_hour(22, 22, 7) && ui_night_hour(0, 22, 7)
          && ui_night_hour(6, 22, 7), "past midnight");
    CHECK(!ui_night_hour(7, 22, 7) && !ui_night_hour(21, 22, 7), "its ends");
    CHECK(ui_night_hour(1, 1, 5) && !ui_night_hour(5, 1, 5)
          && !ui_night_hour(23, 1, 5), "before midnight");
    CHECK(!ui_night_hour(3, 3, 3) && !ui_night_hour(-1, 22, 7), "none");
}

int main(int c, char **v)
{
    (void)c;
    fake_db_dir(v[1]);
    test_albums();
    test_continue();
    test_night();
    printf("albumorder: %d failure(s)\n", bad);
    return bad != 0;
}
