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
/* EQ files and the 10 Bands EQ's text (eqfile_core.h) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "strcasecmp.h"
#include "eqfile_core.h"

static const char *blanks(const char *p)
{
    while (*p == ' ' || *p == '\t')
        p++;
    return p;
}

/* the word w at *p (any case), then a blank, ':' or the end */
static bool word(const char **p, const char *w)
{
    const char *s = blanks(*p);
    size_t n = strlen(w);

    if (strncasecmp(s, w, n) || (s[n] && !strchr(" \t:\r", s[n])))
        return false;
    *p = s + n;
    return true;
}

/* a decimal number times 10, rounded; "." or "," */
static bool tenths(const char **p, int *v)
{
    const char *s = blanks(*p);
    bool neg = *s == '-';
    long n = 0;
    int digits = 0;

    if (*s == '-' || *s == '+')
        s++;
    for (; *s >= '0' && *s <= '9'; s++, digits++)
        if (n < 100000)
            n = n * 10 + (*s - '0');
    n *= 10;
    if (*s == '.' || *s == ',')
    {
        s++;
        if (*s >= '0' && *s <= '9')
        {
            n += *s++ - '0';
            digits++;
            if (*s >= '5' && *s <= '9')
                n++;
        }
        while (*s >= '0' && *s <= '9')
            s++;
    }
    if (!digits)
        return false;
    *v = neg ? -(int)n : (int)n;
    *p = s;
    return true;
}

static int clamp(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

void eqfile_start(struct eqfile *f)
{
    int i;

    memset(f, 0, sizeof(*f));
    for (i = 0; i < EQ_NUM_BANDS; i++)
    {
        f->band[i].type = EQ_FILTER_PEAK;
        f->band[i].cutoff = 1000;
        f->band[i].q = 10;
    }
}

void eqfile_line(struct eqfile *f, const char *p)
{
    static const struct { const char *name; enum eq_filter_type type; } types[]
        = { { "PK", EQ_FILTER_PEAK }, { "PEQ", EQ_FILTER_PEAK },
            { "LSC", EQ_FILTER_LOW_SHELF }, { "LSQ", EQ_FILTER_LOW_SHELF },
            { "LS", EQ_FILTER_LOW_SHELF }, { "HSC", EQ_FILTER_HIGH_SHELF },
            { "HSQ", EQ_FILTER_HIGH_SHELF }, { "HS", EQ_FILTER_HIGH_SHELF } };
    struct eq_band_setting b;
    int v, hz, gain, q = 7;
    unsigned i;

    if (!strncmp(p, "\xef\xbb\xbf", 3))
        p += 3;
    if (word(&p, "Preamp"))
    {
        p = blanks(p);
        if (*p == ':')
            p++;
        if (tenths(&p, &v))
            f->precut = clamp(-v, 0, EQFILE_GAIN_MAX);
        return;
    }
    if (!word(&p, "Filter"))
        return;
    p = strchr(p, ':');
    if (!p)
        return;
    p++;
    if (!word(&p, "ON"))
        return;
    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        if (word(&p, types[i].name))
            break;
    if (i == sizeof(types) / sizeof(types[0]) || f->bands == EQ_NUM_BANDS
        || !word(&p, "Fc") || !tenths(&p, &hz) || !word(&p, "Hz")
        || !word(&p, "Gain") || !tenths(&p, &gain) || !word(&p, "dB")
        || hz < 200 || hz > 200000)
    {
        f->left_out++;
        return;
    }
    if (word(&p, "Q") && !tenths(&p, &q))
        q = 7;
    b.type = types[i].type;
    b.cutoff = (hz + 5) / 10;
    b.gain = clamp(gain, -EQFILE_GAIN_MAX, EQFILE_GAIN_MAX);
    b.q = clamp(q, 1, 100);
    f->band[f->bands++] = b;
}

bool eqfile_end(struct eqfile *f)
{
    int i;

    for (i = 0; i < f->bands; i++)
        if (f->band[i].gain > f->precut)
            f->precut = f->band[i].gain;
    return f->bands > 0;
}

static void drop_end(char *buf, const char *end)
{
    size_t n = strlen(buf), e = strlen(end);

    if (n > e && !strcasecmp(buf + n - e, end))
        buf[n - e] = '\0';
}

void eqfile_shown(const char *file, char *buf, int len)
{
    snprintf(buf, len, "%s", file);
    drop_end(buf, ".txt");
    drop_end(buf, " ParametricEQ");
}

void eqten_parse(const char *text, signed char *gain)
{
    int i, v;

    for (i = 0; i < EQ_NUM_BANDS; i++)
    {
        gain[i] = 0;
        if (text && tenths(&text, &v))
            gain[i] = clamp(v / 10, -EQTEN_MAX, EQTEN_MAX);
        else
            text = NULL;
    }
}

void eqten_format(const signed char *gain, char *buf, int len)
{
    int i, n = 0;

    buf[0] = '\0';
    for (i = 0; i < EQ_NUM_BANDS && n < len; i++)
        n += snprintf(buf + n, len - n, i ? " %d" : "%d", gain[i]);
}

void eqten_at_octaves(struct eqten_at *at)
{
    static const unsigned short hz[EQ_NUM_BANDS] = {
        32, 64, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    int i;

    for (i = 0; i < EQ_NUM_BANDS; i++)
    {
        at->hz[i] = hz[i];
        at->q[i] = i == 0 || i == EQ_NUM_BANDS - 1 ? 7 : 14; /* an octave */
    }
}

void eqten_at_parse(const char *text, struct eqten_at *at)
{
    int i, hz, q;

    for (i = 0; i < EQ_NUM_BANDS; i++)
    {
        if (!text || !tenths(&text, &hz) || !tenths(&text, &q)
            || hz < 200 || hz > 200000 || (i && hz / 10 <= at->hz[i - 1]))
        {
            eqten_at_octaves(at);
            return;
        }
        at->hz[i] = hz / 10;
        at->q[i] = clamp(q / 10, EQTEN_Q_MIN, EQTEN_Q_MAX);
    }
}

void eqten_at_format(const struct eqten_at *at, char *buf, int len)
{
    int i, n = 0;

    buf[0] = '\0';
    for (i = 0; i < EQ_NUM_BANDS && n < len; i++)
        n += snprintf(buf + n, len - n, i ? " %u %u" : "%u %u", at->hz[i],
                      at->q[i]);
}

int eqten_hz_step(const struct eqten_at *at, int i, int d)
{
    /* the octaves' own, and about six between two of them */
    static const unsigned short step[] = {
        20, 22, 25, 28, 32, 36, 40, 45, 50, 57, 64, 72, 80, 90, 100, 112,
        125, 140, 160, 180, 200, 225, 250, 280, 320, 360, 400, 450, 500,
        560, 630, 710, 800, 900, 1000, 1100, 1250, 1400, 1600, 1800, 2000,
        2200, 2500, 2800, 3200, 3600, 4000, 4500, 5000, 5600, 6300, 7100,
        8000, 9000, 10000, 11000, 12500, 14000, 16000, 18000, 20000 };
    int n = sizeof(step) / sizeof(step[0]), k, v = at->hz[i];

    if (d > 0)
    {
        for (k = 0; k < n && step[k] <= v; k++)
            ;
        v = k < n ? step[k] : v;
        return i < EQ_NUM_BANDS - 1 && v >= at->hz[i + 1] ? at->hz[i] : v;
    }
    for (k = n - 1; k >= 0 && step[k] >= v; k--)
        ;
    v = k >= 0 ? step[k] : v;
    return i > 0 && v <= at->hz[i - 1] ? at->hz[i] : v;
}

int eqten_precut(const signed char *gain, const struct eqten_at *at)
{
    struct eqten_at oct;
    int i, j, cut = 0;

    eqten_at_octaves(&oct);
    for (i = 0; i < EQ_NUM_BANDS; i++)
    {
        int sum = gain[i] * 10;

        for (j = 0; j < EQ_NUM_BANDS; j++)
        {
            int lo = at->hz[i < j ? i : j], hi = at->hz[i < j ? j : i];

            if (j == i || gain[j] <= 0
                || (at->hz[i] == oct.hz[i] && at->hz[j] == oct.hz[j]
                    && at->q[i] >= oct.q[i] && at->q[j] >= oct.q[j]))
                continue;
            if (hi * 2 < lo * 3)
                sum += gain[j] * 10;
            else if (hi < lo * 3 || (at->q[j] < 10 && hi < lo * 6))
                sum += gain[j] * 5;
        }
        if (gain[i] > 0 && sum > cut)
            cut = sum;
    }
    return cut > 240 ? 240 : cut;
}
