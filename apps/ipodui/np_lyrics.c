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
 * iPod UI shell: Now Playing lyrics wrapping (Phase 5)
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
/* Pure C on purpose: no Rockbox headers (host-tested by tests/npscreen/). */
#include <stdbool.h>
#include <stddef.h>
#include "np_lyrics.h"

/* A word's time in the text: 0x01, then its 10 ms units, 7 bits a byte with
 * the top bit set (never a break, a space or a tag). Its length at p, or 0. */
static int mark(const char *t, int p, int len, long *ms)
{
    const unsigned char *u = (const unsigned char *)t + p;

    if (p + NP_LYR_MARK > len || u[0] != 1
        || !(u[1] & u[2] & u[3] & 0x80))
        return 0;
    if (ms)
        *ms = (((long)(u[1] & 0x7f) << 14) | ((u[2] & 0x7f) << 7)
               | (u[3] & 0x7f)) * 10;
    return NP_LYR_MARK;
}

static bool is_break(char c)
{
    return c == '\n' || c == '\r';
}

/* One UTF-8 code point at s[0..n): *len gets its byte count (>= 1; a bad
 * byte counts as one Latin-1 character). */
static unsigned utf8_cp(const unsigned char *s, int n, int *len)
{
    unsigned c = s[0];
    int k, need;

    if (c < 0x80)
    {
        *len = 1;
        return c;
    }
    if ((c & 0xe0) == 0xc0)
        need = 1, c &= 0x1f;
    else if ((c & 0xf0) == 0xe0)
        need = 2, c &= 0x0f;
    else if ((c & 0xf8) == 0xf0)
        need = 3, c &= 0x07;
    else
    {
        *len = 1;
        return c;
    }
    if (need >= n)
    {
        *len = 1;
        return s[0];
    }
    for (k = 1; k <= need; k++)
    {
        if ((s[k] & 0xc0) != 0x80)
        {
            *len = 1;
            return s[0];
        }
        c = (c << 6) | (s[k] & 0x3f);
    }
    *len = need + 1;
    return c;
}

/* Skips "[mm:ss.xx]" time tags (and spaces after them) at p */
static int skip_tags(const char *t, int p, int len)
{
    for (;;)
    {
        int q = p + 1, digits = 0;

        if (p >= len || t[p] != '[')
            return p;
        while (q < len && q - p < 14
               && ((t[q] >= '0' && t[q] <= '9') || t[q] == ':'
                   || t[q] == '.'))
        {
            if (t[q] >= '0' && t[q] <= '9')
                digits++;
            q++;
        }
        if (q >= len || t[q] != ']' || digits < 2)
            return p;
        p = q + 1;
        while (p < len && t[p] == ' ')
            p++;
    }
}

static bool para_start(const char *t, int p)
{
    return p == 0 || is_break(t[p - 1]);
}

int np_lyrics_wrap(const char *text, int len, const struct np_lyr_font *f,
                   uint16_t *starts, int max_lines)
{
    const unsigned char *u = (const unsigned char *)text;
    int pos = 0, n = 0;

    if (len > 0xffff)
        len = 0xffff;
    while (pos < len && n < max_lines)
    {
        int b = para_start(text, pos) ? skip_tags(text, pos, len) : pos;
        int i = b, w = 0, brk = -1;

        starts[n++] = (uint16_t)pos;
        for (;;)
        {
            int cl, cw;
            unsigned cp;

            if (i >= len)
            {
                pos = len;
                break;
            }
            if (is_break(text[i]))
            {
                /* CRLF, LF or a lone CR */
                pos = i + ((text[i] == '\r' && i + 1 < len
                            && text[i + 1] == '\n') ? 2 : 1);
                break;
            }
            if ((cl = mark(text, i, len, NULL)))
            {
                i += cl;
                continue;
            }
            cp = utf8_cp(u + i, len - i, &cl);
            cw = f->advance(f->ctx, cp);
            if (w + cw > f->width && i > b && text[i] != ' ')
            {
                pos = brk > b ? brk : i;
                while (pos < len && text[pos] == ' ')
                    pos++;
                break;
            }
            if (text[i] == ' ')
                brk = i + 1;
            w += cw;
            i += cl;
        }
    }
    return n;
}

void np_lyrics_line(const char *text, int len, const uint16_t *starts,
                    int n, int i, int *b, int *e)
{
    int s, t;

    if (i < 0 || i >= n)
    {
        *b = *e = 0;
        return;
    }
    s = starts[i];
    t = i + 1 < n ? starts[i + 1] : len;
    if (t > len)
        t = len;
    if (para_start(text, s))
        s = skip_tags(text, s, t);
    while (t > s)
        if (is_break(text[t - 1]) || text[t - 1] == ' ')
            t--;
        else if (t - s >= NP_LYR_MARK
                 && mark(text, t - NP_LYR_MARK, t, NULL))
            t -= NP_LYR_MARK;
        else
            break;
    while (s < t && (text[s] == ' ' || mark(text, s, t, NULL)))
        s += text[s] == ' ' ? 1 : NP_LYR_MARK;
    *b = s;
    *e = t;
}

/* ---- synchronised lyrics (LRC) ------------------------------------------ */

/* A time between 'open' and 'close' at t[p..len): mm:ss, mm:ss.x to
 * mm:ss.xxx or mm:ss:xx. Its length, 0 if there is none; *ms gets it. */
static int time_tag(const char *t, int p, int len, char open, char close,
                    long *ms)
{
    int q = p, digits;
    long min = 0, sec = 0, frac = 0, unit = 100;

    if (q >= len || t[q++] != open)
        return 0;
    for (digits = 0; q < len && t[q] >= '0' && t[q] <= '9'; q++, digits++)
        min = min * 10 + (t[q] - '0');
    if (digits < 1 || digits > 3 || q >= len || t[q++] != ':')
        return 0;
    for (digits = 0; q < len && t[q] >= '0' && t[q] <= '9'; q++, digits++)
        sec = sec * 10 + (t[q] - '0');
    if (digits < 1 || digits > 2)
        return 0;
    if (q < len && (t[q] == '.' || t[q] == ':'))
        for (q++; q < len && t[q] >= '0' && t[q] <= '9'; q++, unit /= 10)
            frac += (t[q] - '0') * unit;
    if (q >= len || t[q] != close)
        return 0;
    *ms = (min * 60 + sec) * 1000 + frac;
    return q + 1 - p;
}

/* The end of the line at p, past its break (CR, LF or CRLF) */
static int line_after(const char *t, int p, int len)
{
    while (p < len && !is_break(t[p]))
        p++;
    if (p < len)
        p += t[p] == '\r' && p + 1 < len && t[p + 1] == '\n' ? 2 : 1;
    return p;
}

/* "[ar:...]", "[offset:-200]": a header line of an LRC file at t[p..end) */
static bool header_line(const char *t, int p, int end, long *offset)
{
    static const char off[] = "offset:";
    int q = p + 1, k;

    if (t[p] != '[' || q >= end || (t[q] | 0x20) < 'a' || (t[q] | 0x20) > 'z')
        return false;
    while (q < end && (((t[q] | 0x20) >= 'a' && (t[q] | 0x20) <= 'z')
                       || t[q] == '_'))
        q++;
    if (q >= end || t[q] != ':')
        return false;
    for (k = 0; off[k] && p + 1 + k < end; k++)
        if ((t[p + 1 + k] | (off[k] == ':' ? 0 : 0x20)) != off[k])
            break;
    while (end > q && (is_break(t[end - 1]) || t[end - 1] == ' '))
        end--;
    if (t[end - 1] != ']')
        return false;               /* "[Verse: Ann] words" is a line */
    if (!off[k])
    {
        long v = 0;
        bool neg = false;

        for (q++; q < end && t[q] == ' '; q++)
            ;
        if (q < end && (t[q] == '-' || t[q] == '+'))
            neg = t[q++] == '-';
        for (k = 0; k < 6 && t[q] >= '0' && t[q] <= '9'; k++)
            v = v * 10 + (t[q++] - '0');
        *offset = neg ? -v : v;
    }
    return true;
}

int np_lyrics_prepare(char *text, int len, bool *synced, long *offset)
{
    int p, end, out = 0, timed = 0;
    long ms;

    *synced = false;
    *offset = 0;
    for (p = 0; p < len && timed < 2; p = line_after(text, p, len))
        if (time_tag(text, p, len, '[', ']', &ms))
            timed++;
        else if (p == 0 && len > 3 && time_tag(text, 3, len, '[', ']', &ms))
            timed++;                /* after a byte order mark */
    if (timed < 2)
        return len;
    *synced = true;
    p = len >= 3 && (unsigned char)text[0] == 0xef
        && (unsigned char)text[1] == 0xbb
        && (unsigned char)text[2] == 0xbf ? 3 : 0;
    for (; p < len; p = end)
    {
        int n;

        end = line_after(text, p, len);
        if (header_line(text, p, end, offset))
            continue;
        while (p < end)
        {
            n = text[p] == '<' ? time_tag(text, p, end, '<', '>', &ms) : 0;
            if (n)
            {                       /* shorter than any tag */
                p += n;
                ms = ms / 10 < 0x1fffff ? ms / 10 : 0x1fffff;
                text[out++] = 1;
                text[out++] = (char)(0x80 | (ms >> 14));
                text[out++] = (char)(0x80 | ((ms >> 7) & 0x7f));
                text[out++] = (char)(0x80 | (ms & 0x7f));
            }
            else
                text[out++] = text[p++];
        }
    }
    return out;
}

int np_lyrics_at(const char *text, int len, const uint16_t *starts, int n,
                 long ms, long *next)
{
    int i, best = -1;
    long best_ms = -1;

    *next = -1;
    for (i = 0; i < n; i++)
    {
        int p = starts[i], k;
        long t;

        if (!para_start(text, p))
            continue;
        while ((k = time_tag(text, p, len, '[', ']', &t)) > 0)
        {
            /* the same time twice: the first line of the two */
            if (t <= ms && t > best_ms)
            {
                best = i;
                best_ms = t;
            }
            else if (t > ms && (*next < 0 || t < *next))
                *next = t;
            for (p += k; p < len && text[p] == ' '; p++)
                ;
        }
    }
    return best;
}

int np_lyrics_words(const char *text, int len, const uint16_t *starts, int n,
                    int i, long ms, long *next)
{
    int end = np_lyrics_para_end(text, starts, n, i), p, k;
    long t;

    *next = -1;
    end = end < n ? starts[end] : len;
    for (p = i >= 0 && i < n ? starts[i] : end; p < end; p += k ? k : 1)
        if ((k = mark(text, p, end, &t)) && t > ms)
        {
            *next = t;
            return p;
        }
    return end;
}

int np_lyrics_copy(const char *text, int b, int e, char *buf, int size)
{
    int n = 0, k;

    while (b < e && n < size - 1)
        if ((k = mark(text, b, e, NULL)))
            b += k;
        else
            buf[n++] = text[b++];
    buf[n] = '\0';
    return n;
}

int np_lyrics_para_end(const char *text, const uint16_t *starts, int n,
                       int i)
{
    for (i++; i < n && !para_start(text, starts[i]); i++)
        ;
    return i < n ? i : n;
}

static bool line_empty(const char *text, int len, const uint16_t *starts,
                       int n, int i)
{
    int b, e;

    np_lyrics_line(text, len, starts, n, i, &b, &e);
    return e <= b;
}

int np_lyrics_follow_top(const char *text, int len, const uint16_t *starts,
                         int n, int line, bool *sung)
{
    int i = line < 0 ? 0 : line;

    while (i < n && line_empty(text, len, starts, n, i))
        i++;
    *sung = line >= 0 && i == line;
    return i < n ? i : line < 0 ? 0 : line;
}

int np_lyrics_y(const char *text, int len, const uint16_t *starts, int n,
                int i, int lh, int gap)
{
    int k, y = 0;

    for (k = 0; k < i && k < n; k++)
        if (!line_empty(text, len, starts, n, k))
            y += lh + (np_lyrics_para_end(text, starts, n, k) == k + 1
                       ? gap : 0);
    return y;
}
