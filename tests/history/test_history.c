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

/* Host test: which plays are kept, what a year's lists hold, and which
 * songs a smart playlist has. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "config.h"
#include "kernel.h"
#include "tagcache.h"
#include "ipodui/library.h"
#include "ipodui/history.h"
#include "metadata.h"
#include "appevents.h"
#include "timefuncs.h"
#include "settings.h"
#include "dir.h"
#include "file.h"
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

#define N 300
static struct fake_entry e[N];
static int year[N], last[N];
static char name[N][2][24];

static int mtime[N], stars[N];

/* the player, the clock and the disk */
int disk_on;
struct user_settings global_settings;
static time_t now;
static void (*began)(unsigned short, void *), (*ended)(unsigned short, void *);
void add_event(int id, void (*f)(unsigned short, void *))
{
    *(id == PLAYBACK_EVENT_TRACK_CHANGE ? &began : &ended) = f;
}
struct tm *get_time(void) { static struct tm t; return gmtime_r(&now, &t); }
bool tagcache_ui_resumes(const struct mp3entry *id3) { (void)id3; return false; }
bool dir_exists(const char *p) { return file_exists(p); }
int fdprintf(int fd, const char *fmt, ...) { return dprintf(fd, "%s", fmt); }

static void load(void)
{
    int i;

    fake_db_load(e, N);
    for (i = 0; i < N; i++)
    {
        fake_db_set_stat(i, tag_year, year[i]);
        fake_db_set_stat(i, tag_lastplayed, last[i]);
        fake_db_set_stat(i, tag_mtime, mtime[i]);
        fake_db_set_stat(i, tag_rating, stars[i]);
        fake_db_set_flags(i, 0);
    }
}

/* song i heard for ms of len */
static void hear(int i, long ms, long len, int flags)
{
    struct mp3entry id3 = { (char *)e[i].title, (char *)e[i].artist,
                            (char *)e[i].album, 1, len, ms, false };
    struct track_event te = { flags, &id3 };

    began(0, &te);
    current_tick += ms / (1000 / HZ);
    now += ms / 1000;
    ended(0, &te);
}

static int smart(struct lib_smart m, int from, int to, int line)
{
    int rep, n = lib_smart_count(&m, &rep), i;

    if (n != to - from)
        bad++, printf("FAIL %d: %d songs, want %d\n", line, n, to - from);
    int h = lib_smart_open(&m);

    if ((h > 0 ? lib_count(h) : 0) != n)
    {
        printf("FAIL %d: opened %d songs, want %d\n", line,
               h > 0 ? lib_count(h) : h, n);
        bad++;
    }
    if (h > 0)
        lib_close(h);
    if (n > 0 && lib_smart_play(&m) != 0)
        bad++, printf("FAIL %d: not played\n", line);
    for (i = 0; n > 0 && i < fake_pl_n; i++)
        if (fake_pl[i] < from || fake_pl[i] >= to)
        {
            bad++;
            printf("FAIL %d: song %d\n", line, fake_pl[i]);
            break;
        }
    return rep;
}
#define SMART(from, to, ...) \
    smart((struct lib_smart) { __VA_ARGS__ }, from, to, __LINE__)

int main(int c, char **v)
{
    struct lib_played r[LIB_PLAYED_MAX];
    struct lib_played_total t;
    char b[64], line[400];
    int i, k, n, fd;
    FILE *f;

    (void)c;
    fake_db_dir(v[1]);
    for (i = 0; i < N; i++)
    {
        snprintf(name[i][0], 24, "Song %03d", i);
        snprintf(name[i][1], 24, "/m/%03d.m4a", i);
        e[i].title = name[i][0];
        e[i].path = name[i][1];
        e[i].artist = i < 100 ? "Скай" : "B";
        e[i].album = i < 50 ? "One" : i < 100 ? "Two" : "Three";
        last[i] = 1;
        mtime[i] = 1000000;
    }
    load();

    /* what counts */
    CHECK(history_counts(100000, 200000), "half");
    CHECK(!history_counts(99999, 200000), "less than half");
    CHECK(history_counts(240000, 3600000), "4 minutes");
    CHECK(!history_counts(20000, 20000), "too short a song");
    CHECK(history_key("a", "b", NULL) != history_key("ab", NULL, NULL), "key");

    now = 1800000000;                   /* January 2027 */
    history_init();
    hear(3, 200000, 200000, 0);         /* Keep History off: not noted */
    global_settings.ipodui_history = true;
    CHECK(lib_history(2027, 0, r, 50, &t) == 0 && t.plays == 0, "empty");
    hear(1, 200000, 200000, 0);
    hear(1, 150000, 200000, 0);
    hear(2, 50000, 200000, 0);          /* skipped */
    hear(2, 200000, 200000, TEF_REWIND);
    hear(60, 200000, 200000, 0);
    hear(150, 200000, 200000, 0);
    hear(151, 200000, 200000, 0);
    hear(152, 200000, 200000, 0);
    disk_on = 0;
    history_service();
    CHECK(lib_history(2027, 0, r, 50, &t) == 0, "written, the disk off");
    disk_on = 1;
    history_service();
    n = lib_history(2027, LIB_PLAYED_SONGS, r, 50, &t);
    CHECK(n == 5 && r[0].idx == 1 && r[0].plays == 2, "songs %d", n);
    CHECK(t.plays == 6 && t.secs == 1150, "total %d %ld", t.plays, t.secs);
    CHECK(t.hour[8] == 6, "by hour %d", t.hour[8]);
    n = lib_history(2027, LIB_PLAYED_ARTISTS, r, 50, &t);
    CHECK(n == 2 && r[0].plays == 3 && r[1].plays == 3, "artists %d", n);
    n = lib_history(2027, LIB_PLAYED_ALBUMS, r, 50, &t);
    CHECK(n == 3 && r[0].idx >= 100 && r[0].plays == 3 && r[1].plays == 2,
          "albums %d", n);
    CHECK(!strcmp(lib_played_label(1, LIB_PLAYED_ARTISTS, b, 64), "Скай")
          && !strcmp(lib_played_label(1, 0, b, 64), "Song 001"), "label");
    CHECK(!*lib_played_label(N + 5, 0, b, 64), "label of a song gone");

    /* a play of no known time: counted, in no hour */
    {
        struct history_rec u = { now, { 1, 2 }, 100, HISTORY_UNTIMED };

        fd = open("rb/history/2027.dat", O_WRONLY | O_APPEND);
        write(fd, &u, sizeof(u));
        close(fd);
        lib_history(2027, 0, r, 50, &t);
        CHECK(t.plays == 7 && t.hour[8] == 6 && t.secs == 1250, "untimed");
        truncate("rb/history/2027.dat", 16 + 6 * 16);
    }

    /* a cut record goes; the next year has a file of its own; a new
     * database keeps the plays; the log for Last.fm */
    fd = open("rb/history/2027.dat", O_WRONLY | O_APPEND);
    write(fd, "abcde", 5);
    close(fd);
    hear(1, 200000, 200000, 0);
    now += 366 * 86400;
    global_settings.ipodui_lastfm = true;
    hear(2, 200000, 200000, 0);
    global_settings.ipodui_lastfm = false;
    history_flush();
    fake_db_bump();
    n = lib_history(2027, 0, r, 50, &t);
    CHECK(n == 5 && t.plays == 7 && r[0].plays == 3, "after a cut %d %d", n,
          t.plays);
    CHECK(lib_history(2028, 0, r, 50, &t) == 1 && r[0].idx == 2, "2028");
    CHECK(lib_history(0, 0, r, 50, &t) == 6 && t.plays == 8, "all years");
    CHECK(history_year_before(2028) == 2027 && !history_year_before(2027),
          "years");
    CHECK(lib_played_play(r, 6, 2) == 0 && fake_pl_n == 6
          && fake_pl_start == 2 && fake_pl[0] == 1, "played");

    /* many plays, more than wait in RAM or than a list has rows */
    for (k = 0; k < 4; k++)
        for (i = 0; i < N; i++)
        {
            if (i < N - k)
                hear(i, 200000, 200000, 0);
            history_service();
        }
    n = lib_history(2028, 0, r, 50, &t);
    CHECK(n == 50 && t.plays == 1 + 4 * N - 6 && r[0].idx == 2
          && r[0].plays == 5 && r[49].plays == 4, "many %d %d", n, t.plays);

    /* smart playlists: each condition on both sides of its limit */
    now = 1800000000;
    for (i = 0; i < N; i++)
        e[i].playcount = 1, last[i] = 1;
    for (i = 10; i < 20; i++) e[i].genre = "Рок";
    for (i = 20; i < 30; i++) year[i] = 1990 + i - 20;
    year[30] = 2000; year[31] = 1989;
    for (i = 40; i < 50; i++) stars[i] = 8;
    stars[50] = 6;
    for (i = 60; i < 70; i++) e[i].playcount = 10;
    for (i = 80; i < 85; i++) e[i].playcount = 0;
    for (i = 90; i < 95; i++) last[i] = 1000;
    for (i = 100; i < 110; i++) mtime[i] = now - 6 * 86400;
    for (i = 110; i < 115; i++) mtime[i] = now - 8 * 86400;
    for (i = 120; i < 130; i++) e[i].artist = "Один ёж";
    load();
    SMART(0, N, .limit = 0);
    SMART(10, 20, .genre = "Рок");
    SMART(0, 0, .genre = "Джаз");
    SMART(20, 30, .decade = 1990);
    SMART(40, 50, .stars = 4);
    SMART(60, 70, .plays = 10);
    SMART(80, 85, .plays = 255);
    SMART(80, 85, .plays = LIB_SMART_FEWER + 1);
    SMART(25, 26, .decade = 1995, .one_year = 1);
    SMART(80, 85, .limit = 5, .by = LIB_SMART_FEWEST);
    SMART(0, 5, .limit = 5, .by = LIB_SMART_LOWEST);
    SMART(110, 115, .days = 30, .limit = 5, .by = LIB_SMART_OLDEST);
    SMART(90, 95, .last = LIB_SMART_LATELY);
    SMART(100, 110, .days = 7);
    SMART(0, 0, .genre = "Рок", .decade = 1990);
    SMART(120, 130, .artist = "Один ёж");
    SMART(120, 125, .artist = "один ёж", .limit = 5, .by = LIB_SMART_RATED);
    SMART(0, 0, .artist = "Один");      /* whole names */
    SMART(0, 0, .artist = "Один ёж", .genre = "Рок");
    SMART(60, 65, .limit = 5, .by = LIB_SMART_MOST);
    SMART(100, 110, .limit = 10, .by = LIB_SMART_NEWEST);
    SMART(40, 50, .limit = 10, .by = LIB_SMART_RATED);
    CHECK(fake_pl[0] == 40 && !fake_pl_shuffled, "its order");
    {
        struct lib_smart m = { .limit = 200 };

        CHECK(lib_smart_count(&m, &i) == 200, "200 at random");
        m.last = LIB_SMART_NOT_LATELY;
        m.limit = 0;
        CHECK(lib_smart_count(&m, &i) == N - 5, "not lately");
    }
    printf("%s\n", bad ? "FAILED" : "history: ok");
    return bad != 0;
}
