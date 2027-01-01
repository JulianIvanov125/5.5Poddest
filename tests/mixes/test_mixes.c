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

/* Host test: which songs the Smart Mixes hold, their order and limits, and
 * what is played (library.c). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "config.h"
#include "tagcache.h"
#include "ipodui/library.h"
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

#define N 900
static struct fake_entry e[N];
static int year[N], last[N];
static char name[N][2][24];

static void load(void)
{
    int i;

    fake_db_load(e, N);
    for (i = 0; i < N; i++)
    {
        fake_db_set_stat(i, tag_year, year[i]);
        fake_db_set_stat(i, tag_lastplayed, last[i]);
        fake_db_set_flags(i, 0);
    }
}

static void clear(void)
{
    int i;

    memset(e, 0, sizeof(e));
    memset(year, 0, sizeof(year));
    memset(last, 0, sizeof(last));
    for (i = 0; i < N; i++)
    {
        snprintf(name[i][0], 24, "Song %03d", i);
        snprintf(name[i][1], 24, "/m/%03d.m4a", i);
        e[i].title = name[i][0];
        e[i].path = name[i][1];
        e[i].artist = "A";
        e[i].album = "B";
        e[i].playcount = 1;             /* in neither mix of plays */
        last[i] = 1000;
    }
}

/* plays m and checks that every song of [from, to), and
 * no other, is in the queue once */
static void played(const struct lib_mix *m, int from, int to)
{
    static int seen[N];
    int i;

    memset(seen, 0, sizeof(seen));
    CHECK(lib_mix_play(m) == 0, "kind %d not played", m->kind);
    CHECK(fake_pl_n == to - from, "kind %d: %d songs, want %d", m->kind,
          fake_pl_n, to - from);
    for (i = 0; i < fake_pl_n && i < N; i++)
        if (fake_pl[i] >= 0 && fake_pl[i] < N)
            seen[fake_pl[i]]++;
    for (i = 0; i < N; i++)
        CHECK(seen[i] == (i >= from && i < to), "kind %d: song %d %d times",
              m->kind, i, seen[i]);
}

int main(int c, char **v)
{
    struct lib_mix m[LIB_MIX_MAX];
    char g[40];
    int i, n;

    (void)c;
    fake_db_dir(v[1]);

    /* nothing big enough: 49 of a genre */
    clear();
    for (i = 0; i < LIB_MIX_LEAST - 1; i++)
        e[i].genre = "Pop";
    load();
    CHECK(lib_mixes(m) == 0, "a mix of 49 songs");

    /* each kind, on both sides of its limits */
    clear();
    for (i = 0; i < 60; i++)            /* forgotten: just old enough */
        e[i].playcount = LIB_MIX_PLAYS, last[i] = 1000 - LIB_MIX_RECENT;
    for (i = 60; i < 120; i++)          /* played too lately */
        e[i].playcount = LIB_MIX_PLAYS, last[i] = 1001 - LIB_MIX_RECENT;
    for (i = 120; i < 180; i++)         /* long ago, not often enough */
        e[i].playcount = LIB_MIX_PLAYS - 1, last[i] = 1;
    for (i = 200; i < 270; i++)
        e[i].playcount = 0, last[i] = 0;
    for (i = 300; i < 380; i++)
        e[i].genre = "Рок";
    e[333].playcount = 9;               /* the mix's cover */
    for (i = 400; i < 490; i++)
        year[i] = 1990 + i % 10;
    year[490] = 1989; year[491] = 2000; year[492] = 19; year[493] = 99999;
    load();
    n = lib_mixes(m);
    CHECK(n == 5, "%d mixes", n);
    if (n == 5)
    {
        CHECK(m[0].kind == LIB_MIX_TOP && m[0].songs == 121
              && m[0].value == 3 && m[0].rep == 333,
              "top: kind %d, %d songs of %d plays", m[0].kind, m[0].songs,
              m[0].value);
        CHECK(m[1].kind == LIB_MIX_FORGOTTEN && m[1].songs == 60,
              "forgotten: kind %d, %d", m[1].kind, m[1].songs);
        CHECK(m[2].kind == LIB_MIX_NEVER && m[2].songs == 70,
              "never: kind %d, %d", m[2].kind, m[2].songs);
        CHECK(m[3].kind == LIB_MIX_DECADE && m[3].songs == 90
              && m[3].value == 1990, "decade: %d", m[3].value);
        CHECK(m[4].kind == LIB_MIX_GENRE && m[4].songs == 80
              && m[4].rep == 333, "genre: song %d", m[4].rep);
        CHECK(!strcmp(lib_mix_genre(&m[4], g, sizeof(g)), "Рок"), "%s", g);
        for (i = 0; i < n; i++)
        {
            int c[LIB_COVERS_MAX], k, h = lib_mix_open(&m[i]);

            CHECK(h > 0 && lib_count(h) == m[i].songs, "kind %d opened: %d",
                  m[i].kind, h > 0 ? lib_count(h) : h);
            if (h > 0)
                lib_close(h);
            k = lib_mix_covers(&m[i], c, LIB_COVERS_MAX);
            CHECK(k <= LIB_COVERS_MAX, "kind %d: %d covers", m[i].kind, k);
            while (k-- > 0)
                CHECK(k ? lib_track_art_key(c[k]) != lib_track_art_key(c[0])
                        : c[0] == m[i].rep, "kind %d: cover %d", m[i].kind, k);
        }
        played(&m[1], 0, 60);
        played(&m[2], 200, 270);
        played(&m[3], 400, 490);
        played(&m[4], 300, 380);
    }

    /* books, podcasts and videos are in none */
    for (i = 300; i < 380; i++)
        fake_db_set_flags(i, i % 3 == 0 ? TAGCACHE_UI_AUDIOBOOK
            : i % 3 == 1 ? TAGCACHE_UI_PODCAST : TAGCACHE_UI_VIDEO);
    CHECK(lib_mixes(m) == 4, "books, podcasts or videos in a mix");

    /* too many songs with the fewest plays of the top 100: the ones above */
    clear();
    for (i = 0; i < 400; i++)
        e[i].playcount = i < 60 ? 5 : 4;
    load();
    n = lib_mixes(m);
    CHECK(n == 1 && m[0].kind == LIB_MIX_TOP && m[0].songs == 60, "top: %d", n);
    if (n == 1)
        played(&m[0], 0, 60);

    /* never more than LIB_MIX_MAX */
    clear();
    for (i = 0; i < N; i++)
        year[i] = 1900 + 10 * (i / 60);
    load();
    n = lib_mixes(m);
    CHECK(n == LIB_MIX_MAX, "%d of 15 decades", n);

    /* the 100 newest files; none if all came at one moment */
    clear();
    load();
    for (i = 0; i < N; i++)
        fake_db_set_stat(i, tag_mtime, 5000 + (i + N - 600) % N);
    n = lib_mixes(m);
    CHECK(n == 1 && m[0].kind == LIB_MIX_ADDED && m[0].songs == 100
          && m[0].rep == 599, "added: %d mixes, %d songs, cover %d", n,
          m[0].songs, m[0].rep);
    if (n == 1)
        played(&m[0], 500, 600);
    for (i = 0; i < N; i++)
        fake_db_set_stat(i, tag_mtime, 5000);
    CHECK(lib_mixes(m) == 0, "added: files of one moment");

    /* a mix kept over a smaller library, and no library */
    m[0].rep = N;
    CHECK(lib_mix_play(&m[0]) < 0, "a song past the end");
    CHECK(!*lib_mix_genre(&m[0], g, sizeof(g)), "a genre past the end");
    fake_db_usable(false);
    CHECK(lib_mixes(m) == 0, "mixes without a library");
    fake_db_usable(true);

    printf("mixes: %d failure(s)\n", bad);
    return bad != 0;
}
