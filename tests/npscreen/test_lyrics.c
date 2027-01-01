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

/* Host tests for apps/ipodui/np_lyrics.c (Now Playing lyrics wrap). */
#include <string.h>
#include <stdlib.h>
#include "np_lyrics.h"
#include "check.h"

/* a fixed-pitch "font": every code point 7 px, a space 4 */
static int adv(void *ctx, unsigned cp)
{
    (void)ctx;
    return cp == ' ' ? 4 : 7;
}

static int lines(const char *t, int width, uint16_t *st, int max)
{
    struct np_lyr_font f = { adv, NULL, width };
    return np_lyrics_wrap(t, (int)strlen(t), &f, st, max);
}

static int line_is(const char *t, const uint16_t *st, int n, int i,
                   const char *want)
{
    int b, e;
    np_lyrics_line(t, (int)strlen(t), st, n, i, &b, &e);
    return (int)strlen(want) == e - b && !memcmp(t + b, want, e - b);
}

int main(void)
{
    uint16_t st[64];
    const char *t;
    int n;

    /* line breaks: LF, CRLF, CR; a blank line is kept */
    t = "one\ntwo\r\nthree\rfour\n\nfive\n";
    n = lines(t, 300, st, 64);
    CHECK_EQ(n, 6);
    CHECK(line_is(t, st, n, 0, "one"));
    CHECK(line_is(t, st, n, 1, "two"));
    CHECK(line_is(t, st, n, 2, "three"));
    CHECK(line_is(t, st, n, 3, "four"));
    CHECK(line_is(t, st, n, 4, ""));
    CHECK(line_is(t, st, n, 5, "five"));

    /* word wrap at the last space that fits: 7 px chars, 4 px spaces,
     * 60 px = "aaaa bbbb" is 7*8 + 4 = 60 */
    t = "aaaa bbbb cccc dddd";
    n = lines(t, 60, st, 64);
    CHECK_EQ(n, 2);
    CHECK(line_is(t, st, n, 0, "aaaa bbbb"));
    CHECK(line_is(t, st, n, 1, "cccc dddd"));

    /* a word wider than the line breaks between characters */
    t = "abcdefghijkl";
    n = lines(t, 35, st, 64);
    CHECK_EQ(n, 3);
    CHECK(line_is(t, st, n, 0, "abcde"));
    CHECK(line_is(t, st, n, 2, "kl"));

    /* LRC time tags are skipped, also for the width */
    t = "[00:12.34]hello\n[01:02]world [x]";
    n = lines(t, 300, st, 64);
    CHECK_EQ(n, 2);
    CHECK(line_is(t, st, n, 0, "hello"));
    CHECK(line_is(t, st, n, 1, "world [x]"));
    t = "[00:12.34][00:40.00] x\n";
    n = lines(t, 7, st, 64);
    CHECK_EQ(n, 1);
    CHECK(line_is(t, st, n, 0, "x"));

    /* UTF-8: a multi-byte character is one advance, never split */
    t = "\xc3\xa9\xc3\xa9\xc3\xa9";     /* three e-acute */
    n = lines(t, 14, st, 64);
    CHECK_EQ(n, 2);
    CHECK_EQ(st[1], 4);

    /* the line cap and empty text */
    n = lines("a\nb\nc\nd\n", 300, st, 3);
    CHECK_EQ(n, 3);
    CHECK_EQ(lines("", 300, st, 64), 0);
    CHECK_EQ(np_lyrics_max_top(20, 9), 11);
    CHECK_EQ(np_lyrics_max_top(5, 9), 0);
    /* synchronised lyrics: the header, the word times and the mark go */
    {
        char b[256];
        bool sync;
        long off, next;
        int len;

        strcpy(b, "\xef\xbb\xbf[ar:Ann]\r\n[offset:-250]\n[00:01.50]one two\n"
                  "[00:03.00]<00:03.00>thr<00:03.40>ee\n[00:05]\n"
                  "[Verse: x] y\n[00:07.123][01:00:50]four\n");
        len = np_lyrics_prepare(b, (int)strlen(b), &sync, &off);
        b[len] = '\0';
        CHECK(sync);
        CHECK_EQ(off, -250);
#define T300 "\x01\x80\x82\xac"
#define T340 "\x01\x80\x82\xd4"
        CHECK(!strcmp(b, "[00:01.50]one two\n[00:03.00]" T300 "thr" T340
                         "ee\n[00:05]\n"
                         "[Verse: x] y\n[00:07.123][01:00:50]four\n"));
        /* 28 px: "one two" takes two screen lines */
        n = lines(b, 28, st, 64);
        CHECK(line_is(b, st, n, 0, "one"));
        CHECK(line_is(b, st, n, 1, "two"));
        CHECK_EQ(np_lyrics_para_end(b, st, n, 0), 2);
        CHECK_EQ(np_lyrics_at(b, len, st, n, 0, &next), -1);
        CHECK_EQ(next, 1500);
        CHECK_EQ(np_lyrics_at(b, len, st, n, 1500, &next), 0);
        CHECK_EQ(next, 3000);
        n = lines(b, 300, st, 64);
        CHECK_EQ(np_lyrics_at(b, len, st, n, 4999, &next), 1);
        CHECK(line_is(b, st, n, 1, "thr" T340 "ee"));
        {   /* the words sung, and the text without their times */
            char w[16];
            int f, e, k;

            np_lyrics_line(b, len, st, n, 1, &f, &e);
            CHECK_EQ(np_lyrics_copy(b, f, e, w, sizeof(w)), 5);
            CHECK(!strcmp(w, "three"));
            CHECK_EQ(np_lyrics_copy(b, f, e, w, 3), 2);
            k = np_lyrics_words(b, len, st, n, 1, 3000, &next);
            CHECK_EQ(next, 3400);
            CHECK_EQ(np_lyrics_copy(b, f, k, w, sizeof(w)), 3);
            k = np_lyrics_words(b, len, st, n, 1, 3400, &next);
            CHECK_EQ(next, -1);
            CHECK_EQ(k, st[2]);
            /* a line without them is sung whole */
            CHECK_EQ(np_lyrics_words(b, len, st, n, 0, 0, &next), st[1]);
            CHECK_EQ(next, -1);
        }
        CHECK_EQ(np_lyrics_at(b, len, st, n, 6000, &next), 2);  /* a pause */
        CHECK_EQ(next, 7123);
        CHECK_EQ(np_lyrics_at(b, len, st, n, 7123, &next), 4);
        CHECK_EQ(next, 60500);
        CHECK_EQ(np_lyrics_at(b, len, st, n, 70000, &next), 4); /* again */
        CHECK_EQ(next, -1);

        /* the page: the line sung, the next one in a pause, and before
         * the first; a pause takes no room, a song line's end a gap */
        {
            bool sung;

            CHECK_EQ(np_lyrics_follow_top(b, len, st, n, -1, &sung), 0);
            CHECK(!sung);
            CHECK_EQ(np_lyrics_follow_top(b, len, st, n, 1, &sung), 1);
            CHECK(sung);
            CHECK_EQ(np_lyrics_follow_top(b, len, st, n, 2, &sung), 3);
            CHECK(!sung);
            CHECK_EQ(np_lyrics_y(b, len, st, n, 0, 37, 16), 0);
            CHECK_EQ(np_lyrics_y(b, len, st, n, 3, 37, 16), 106);
            n = lines(b, 28, st, 64);           /* one | two | three.. */
            CHECK_EQ(np_lyrics_y(b, len, st, n, 2, 37, 16), 90);
        }

        /* text without times, or with one alone, is left as it is */
        strcpy(b, "[Verse: x]\n[00:01]a\n<00:01>b\n");
        n = (int)strlen(b);
        CHECK_EQ(np_lyrics_prepare(b, n, &sync, &off), n);
        CHECK(!sync);
        CHECK_EQ(np_lyrics_prepare(b, 0, &sync, &off), 0);
        /* cut anywhere, it stays inside */
        t = "\xef\xbb\xbf[ar:A]\n[00:01.5]a<00:02.0>b\r\n[00:02]c";
        for (n = 0; n <= (int)strlen(t); n++)
        {
            char *h = malloc(n ? n : 1);
            memcpy(h, t, n);
            len = np_lyrics_prepare(h, n, &sync, &off);
            CHECK(len <= n);
            np_lyrics_at(h, len, st, np_lyrics_wrap(h, len,
                &(struct np_lyr_font){ adv, NULL, 300 }, st, 64), 9, &next);
            free(h);
        }
    }
    CHECK_DONE("test_lyrics");
}
