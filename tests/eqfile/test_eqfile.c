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

/* Host test: EQ files as AutoEq and Equalizer APO write them, and the
 * 10 Bands EQ's text (apps/ipodui/eqfile_core.c). */
#include <stdio.h>
#include <string.h>
#include "ipodui/eqfile_core.h"

static int bad, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { bad++; \
    printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

static bool parse(struct eqfile *f, const char *text)
{
    char line[128];

    eqfile_start(f);
    while (*text)
    {
        size_t n = strcspn(text, "\n");

        snprintf(line, sizeof(line), "%.*s", (int)n, text);
        eqfile_line(f, line);
        text += n + (text[n] == '\n');
    }
    return eqfile_end(f);
}

static void band(const struct eqfile *f, int i, int type, int hz, int gain,
                 int q)
{
    const struct eq_band_setting *b = &f->band[i];

    CHECK((int)b->type == type && b->cutoff == hz && b->gain == gain
          && b->q == q, "band %d: %d %d %d %d", i, b->type, b->cutoff,
          b->gain, b->q);
}

int main(void)
{
    struct eqfile f;
    signed char g[EQ_NUM_BANDS];
    char buf[EQTEN_TEXT_LEN], many[2000] = "";
    int i;

    /* a file of made-up values in AutoEq's form, with a DOS end of line */
    CHECK(parse(&f, "Preamp: -6.2 dB\r\n"
                "Filter 1: ON LSC Fc 105 Hz Gain 5.5 dB Q 0.70\r\n"
                "Filter 2: ON PK Fc 1234 Hz Gain -2.35 dB Q 1.41\r\n"
                "Filter 3: ON HSC Fc 10000 Hz Gain 0.0 dB Q 0.70\r\n"),
          "refused");
    CHECK(f.bands == 3 && f.left_out == 0 && f.precut == 62, "%d %d %d",
          f.bands, f.left_out, f.precut);
    band(&f, 0, EQ_FILTER_LOW_SHELF, 105, 55, 7);
    band(&f, 1, EQ_FILTER_PEAK, 1234, -24, 14);
    band(&f, 2, EQ_FILTER_HIGH_SHELF, 10000, 0, 7);
    for (i = 3; i < EQ_NUM_BANDS; i++)
        CHECK(f.band[i].gain == 0 && f.band[i].cutoff && f.band[i].q,
              "band %d isn't flat", i);

    /* Equalizer APO's: a mark first, spaces, other names, a comma */
    CHECK(parse(&f, "\xef\xbb\xbfPreamp: -3 dB\n"
                "# Filter 9: ON PK Fc 100 Hz Gain 9 dB Q 1\n"
                "Filter  1: ON  PEQ  Fc  63,5 Hz  Gain 2,5 dB  Q 1,5\n"
                "Filter  2: OFF PK Fc 100 Hz Gain 9 dB Q 1\n"
                "Filter: ON LS Fc 80 Hz Gain -1 dB\n"
                "filter 3: on hs fc 8000 hz gain +2 db\n"), "refused");
    CHECK(f.bands == 3 && f.precut == 30, "%d %d", f.bands, f.precut);
    band(&f, 0, EQ_FILTER_PEAK, 64, 25, 15);
    band(&f, 1, EQ_FILTER_LOW_SHELF, 80, -10, 7);
    band(&f, 2, EQ_FILTER_HIGH_SHELF, 8000, 20, 7);

    /* never over the volume limit: no preamp, a positive or a small one */
    CHECK(parse(&f, "Filter 1: ON PK Fc 100 Hz Gain 8 dB Q 1\n")
          && f.precut == 80, "no preamp: %d", f.precut);
    CHECK(parse(&f, "Preamp: 4 dB\nFilter 1: ON PK Fc 100 Hz Gain 8 dB Q 1\n")
          && f.precut == 80, "positive preamp: %d", f.precut);
    CHECK(parse(&f, "Preamp: 4 dB\nFilter 1: ON PK Fc 100 Hz Gain -8 dB Q 1\n")
          && f.precut == 0, "positive preamp, a cut: %d", f.precut);

    /* values out of range, unknown and broken filters */
    CHECK(parse(&f, "Preamp: -99999999999999 dB\n"
                "Filter 1: ON PK Fc 100 Hz Gain 999999999999 dB Q 9999999\n"
                "Filter 2: ON NO Fc 100 Hz Gain 1 dB Q 1\n"
                "Filter 3: ON PK Fc 5 Hz Gain 1 dB Q 1\n"
                "Filter 4: ON PK Fc 30000 Hz Gain 1 dB Q 1\n"
                "Filter 5: ON PK Fc Hz Gain 1 dB Q 1\n"
                "Filter 6: ON PK Fc 100 Hz Gain dB\n"
                "Filter 7: ON PK\nFilter 8: ON\nFilter 9:\nFilter\n"
                "Filter 1: ON PK Fc 200 Hz Gain 1 dB Q 0\n"), "refused");
    CHECK(f.bands == 2 && f.left_out == 7 && f.precut == EQFILE_GAIN_MAX,
          "%d %d %d", f.bands, f.left_out, f.precut);
    band(&f, 0, EQ_FILTER_PEAK, 100, EQFILE_GAIN_MAX, 100);
    CHECK(f.band[1].q == 1, "q %d", f.band[1].q);

    /* more than there are bands; none */
    for (i = 0; i < EQ_NUM_BANDS + 2; i++)
        sprintf(many + strlen(many),
                "Filter %d: ON PK Fc %d Hz Gain 1 dB Q 1\n", i, 100 + i);
    CHECK(parse(&f, many) && f.bands == EQ_NUM_BANDS && f.left_out == 2,
          "%d %d", f.bands, f.left_out);
    CHECK(!parse(&f, "Preamp: -6 dB\nGraphicEQ: 20 1.0; 21 1.0\n"),
          "a file with no filter");
    CHECK(!parse(&f, ""), "an empty file");

    eqfile_shown("HD 000 ParametricEQ.txt", buf, sizeof(buf));
    CHECK(!strcmp(buf, "HD 000"), "%s", buf);
    eqfile_shown("My own.TXT", buf, sizeof(buf));
    CHECK(!strcmp(buf, "My own"), "%s", buf);

    /* the 10 Bands EQ: the longest text fits and comes back */
    for (i = 0; i < EQ_NUM_BANDS; i++)
        g[i] = -EQTEN_MAX;
    eqten_format(g, buf, sizeof(buf));
    memset(g, 1, sizeof(g));
    eqten_parse(buf, g);
    for (i = 0; i < EQ_NUM_BANDS; i++)
        CHECK(g[i] == -EQTEN_MAX, "band %d %d of '%s'", i, g[i], buf);
    {
        struct eqten_at at, oct;
        char text[EQTEN_AT_LEN];
        signed char up[EQ_NUM_BANDS] = { 0, 0, 0, 0, 6, 6 };
        int n;

        eqten_at_octaves(&oct);
        eqten_at_parse("", &at);
        CHECK(!memcmp(&at, &oct, sizeof(at)), "empty: octaves%s", "");
        eqten_at_parse("32 7 30 14 125 14 250 14 500 14 1000 14 2000 14 "
                       "4000 14 8000 14 16000 7", &at);
        CHECK(!memcmp(&at, &oct, sizeof(at)), "falling: octaves%s", "");
        CHECK(eqten_precut(up, &oct) == 60, "octaves' precut %d",
              eqten_precut(up, &oct));
        at = oct;
        for (n = 0; n < 40; n++)
            at.hz[4] = eqten_hz_step(&at, 4, 1);
        CHECK(at.hz[4] == 900, "500 up to %d", at.hz[4]);
        CHECK(eqten_precut(up, &at) == 120, "moved together: precut %d",
              eqten_precut(up, &at));
        for (n = 0; n < 80; n++)
            at.hz[4] = eqten_hz_step(&at, 4, -1);
        CHECK(at.hz[4] == 280, "down to %d", at.hz[4]);
        for (n = 0; n < EQ_NUM_BANDS; n++)
        {
            at.hz[n] = 20000 - EQ_NUM_BANDS + n;
            at.q[n] = EQTEN_Q_MAX;
        }
        eqten_at_format(&at, text, sizeof(text));
        eqten_at_parse(text, &oct);
        CHECK(!memcmp(&at, &oct, sizeof(at)), "longest kept: '%s'", text);
    }
    eqten_parse("3 -4 99 x 5", g);
    CHECK(g[0] == 3 && g[1] == -4 && g[2] == EQTEN_MAX && !g[3] && !g[4],
          "%d %d %d %d %d", g[0], g[1], g[2], g[3], g[4]);
    eqten_parse("", g);
    for (i = 0; i < EQ_NUM_BANDS; i++)
        CHECK(g[i] == 0, "empty: band %d %d", i, g[i]);

    printf("eqfile: %d checks, %d failure(s)\n", checks, bad);
    return bad != 0;
}
