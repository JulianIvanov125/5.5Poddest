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
 * iPod UI shell: Night Mode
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

/* Listening History: a record of every song heard, for the lists of a
 * year's songs, artists and albums (library.c lib_history()). A play is
 * noted as it ends, on the audio thread, in RAM; the file is written when
 * the disk turns anyway, at a power-off and before USB. With the Last.fm
 * Log on, a line a play goes to /.scrobbler.log too, the format the
 * uploaders read. The idea is RockWheel's.
 *
 * Trace: history play secs=<s>, history flush n=<records> */
#include "config.h"
#include <stdio.h>
#include <string.h>
#include "system.h"
#include "kernel.h"
#include "file.h"
#include "dir.h"
#include "rbpaths.h"
#include "settings.h"
#include "timefuncs.h"
#include "appevents.h"
#include "playback.h"
#include "metadata.h"
#include "storage.h"
#include "tagcache.h"
#include "ipodui/anim.h"        /* UPDATE_TRACE */
#include "ipodui/history.h"

#define HEAD        16
#define PLAYS       48          /* wait in RAM */
#define TEXT        4096
#define SCROBBLER   "/.scrobbler.log"

static const char head[HEAD] = "PBHP\1";

/* filled by the audio thread, emptied by history_flush(): the threads
 * switch only where they yield */
static struct history_rec play[PLAYS];
static int plays;
static char text[TEXT];
static int text_n;
static long began;              /* tick the song began */

static uint64_t mix(uint64_t h, const char *s)
{
    int i;

    for (i = 0; s && s[i] && i < 100; i++)
        h = (h ^ (unsigned char)s[i]) * 0x100000001b3ull;
    return (h ^ 0xff) * 0x100000001b3ull;
}

uint64_t history_key(const char *title, const char *artist,
                     const char *album)
{
    uint64_t h = mix(mix(mix(0xcbf29ce484222325ull, title), artist), album);

    return h ? h : 1;
}

bool history_counts(unsigned long heard, unsigned long length)
{
    return heard >= 240000 || (length >= 30000 && heard >= length / 2);
}

static const char *plain(const char *s, char *buf, size_t len)
{
    size_t i;

    for (i = 0; s && s[i] && i < len - 1; i++)
        buf[i] = (unsigned char)s[i] < ' ' ? ' ' : s[i];
    buf[i] = '\0';
    return buf;
}

static void scrobble(const struct mp3entry *id3, uint32_t when)
{
    char a[100], b[100], t[100];
    int n;

    if (!id3->artist || !id3->title)
        return;
    n = snprintf(text + text_n, TEXT - text_n,
                 "%s\t%s\t%s\t%d\t%lu\tL\t%lu\t\n",
                 plain(id3->artist, a, sizeof(a)),
                 plain(id3->album, b, sizeof(b)),
                 plain(id3->title, t, sizeof(t)),
                 MAX(id3->tracknum, 0), id3->length / 1000,
                 (unsigned long)when);
    if (n > 0 && n < TEXT - text_n)
        text_n += n;
}

static void song_began(unsigned short id, void *data)
{
    (void)id; (void)data;
    began = current_tick;
}

static void song_ended(unsigned short id, void *data)
{
    const struct track_event *te = data;
    const struct mp3entry *id3 = te ? te->id3 : NULL;
    unsigned long heard;
    struct tm *tm;
    uint64_t key;
    uint32_t when;

    (void)id;
    if (!id3 || (te->flags & TEF_REWIND) || id3->is_audiobook
        || tagcache_ui_resumes(id3))
        return;
    /* the place reached, but no more than the time since it began: a seek
     * is not heard */
    heard = MIN(id3->elapsed, (unsigned long)(current_tick - began)
                              * (1000 / HZ));
    began = current_tick;
    if (!history_counts(heard, id3->length))
        return;
    if (!global_settings.ipodui_history)
        return;
    tm = get_time();
    if (!valid_time(tm) || tm->tm_year + 1900 < HISTORY_FIRST)
        return;
    when = (uint32_t)mktime(tm);
    if (global_settings.ipodui_lastfm)
        scrobble(id3, when - heard / 1000);
    if (plays == PLAYS)
        return;
    key = history_key(id3->title, id3->artist, id3->album);
    play[plays++] = (struct history_rec) {
        when, { (uint32_t)key, (uint32_t)(key >> 32) },
        MIN(heard / 1000, 0xffff), 0 };
    UPDATE_TRACE("history play secs=%lu", heard / 1000);
}

void history_init(void)
{
    began = current_tick;
    add_event(PLAYBACK_EVENT_TRACK_CHANGE, song_began);
    add_event(PLAYBACK_EVENT_TRACK_FINISH, song_ended);
}

static void path_of(int year, char *buf, size_t len)
{
    snprintf(buf, len, HISTORY_DIR "/%d.dat", year);
}

static int year_of(const struct history_rec *r)
{
    time_t t = r->when;
    struct tm tm;

    gmtime_r(&t, &tm);
    return tm.tm_year + 1900;
}

/* One year's records at the end of its file; a record a power cut left
 * half written goes */
static bool append(const struct history_rec *r, int n)
{
    char path[MAX_PATH];
    off_t end;
    bool ok;
    int fd;

    if (!dir_exists(HISTORY_DIR))
        mkdir(HISTORY_DIR);
    path_of(year_of(r), path, sizeof(path));
    fd = open(path, O_RDWR | O_CREAT, 0666);
    if (fd < 0)
        return false;
    end = lseek(fd, 0, SEEK_END);
    if (end < HEAD)
    {
        lseek(fd, 0, SEEK_SET);
        ok = write(fd, head, HEAD) == HEAD;
    }
    else
        ok = lseek(fd, end - (end - HEAD) % (off_t)sizeof(*r), SEEK_SET) >= 0;
    ok = ok && write(fd, r, n * sizeof(*r)) == (ssize_t)(n * sizeof(*r));
    return close(fd) == 0 && ok;
}

static void append_text(const char *s, int n)
{
    int fd = open(SCROBBLER, O_RDWR | O_CREAT | O_APPEND, 0666);

    if (fd < 0)
        return;
    if (lseek(fd, 0, SEEK_END) == 0)
        fdprintf(fd, "#AUDIOSCROBBLER/1.1\n#TZ/UNKNOWN\n"
                     "#CLIENT/5.5Poddest\n");
    write(fd, s, n);
    close(fd);
}

void history_flush(void)
{
    static struct history_rec out[PLAYS];
    static char out_text[TEXT];
    static bool busy;
    int n = plays, tn = text_n, i, k;

    if (busy || (n == 0 && tn == 0))
        return;
    busy = true;
    memcpy(out, play, n * sizeof(*out));    /* a song may end meanwhile */
    memcpy(out_text, text, tn);
    plays = text_n = 0;
    for (i = 0; i < n; i = k)
    {
        for (k = i + 1; k < n && year_of(&out[k]) == year_of(&out[i]); k++)
            ;
        if (!append(out + i, k - i))
            UPDATE_TRACE("history failed n=%d", k - i);
    }
    if (tn > 0)
        append_text(out_text, tn);
    UPDATE_TRACE("history flush n=%d", n);
    busy = false;
}

void history_service(void)
{
    if ((plays > 0 || text_n > 0)
        && (storage_disk_is_active() || plays > PLAYS * 3 / 4
            || text_n > TEXT * 3 / 4))
        history_flush();
}

int history_open(int year)
{
    char path[MAX_PATH], h[HEAD];
    int fd;

    path_of(year, path, sizeof(path));
    fd = open(path, O_RDONLY);
    if (fd >= 0 && (read(fd, h, HEAD) != HEAD || memcmp(h, head, HEAD)))
    {
        close(fd);
        fd = -1;
    }
    return fd;
}

int history_read(int fd, struct history_rec *r, int max)
{
    ssize_t n = read(fd, r, max * sizeof(*r));

    return n < 0 ? 0 : (int)(n / (ssize_t)sizeof(*r));
}

int history_count(int year)
{
    int one = year, n = 0, fd;

    if (year == 0)
        year = history_year_before(2100);
    for (; year; year = one ? 0 : history_year_before(year))
        if ((fd = history_open(year)) >= 0)
        {
            n += (int)((lseek(fd, 0, SEEK_END) - HEAD)
                       / (off_t)sizeof(struct history_rec));
            close(fd);
        }
    return n;
}

int history_year_before(int year)
{
    char path[MAX_PATH];

    while (--year >= HISTORY_FIRST)
    {
        path_of(year, path, sizeof(path));
        if (file_exists(path))
            return year;
    }
    return 0;
}

bool history_clear(int year)
{
    char path[MAX_PATH];
    int one = year;
    bool ok = true;

    history_flush();                    /* what waits belongs to it, too */
    for (year = year ? year : history_year_before(2100); year && ok;
         year = one ? 0 : history_year_before(year))
    {
        path_of(year, path, sizeof(path));
        ok = !file_exists(path) || remove(path) == 0;
    }
    UPDATE_TRACE("history clear year=%d ok=%d", one, ok);
    return ok;
}
