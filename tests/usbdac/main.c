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
/* usb_dac_core.h: the ring, the feedback's bytes and loop, the volume */
#include <stdio.h>
#include <string.h>
#include "usb_dac_core.h"

static int bad, checks;
#define CHECK(c) do { checks++; if (!(c)) { bad++; \
    printf("line %d: %s\n", __LINE__, #c); } } while (0)

/* A computer that sends what it is asked, a player whose clock is ppm off,
 * for ms milliseconds: the ring's extremes in the last half */
static void loop(uint32_t rate, int ppm, int ms, int lose, int *lo, int *hi)
{
    struct dac_ring r;
    uint32_t ask = (uint64_t)rate * 65536 / 1000, len = 0, frac = 0;
    double due = 0, left = 0, per = rate / 1000.0 * (1 + ppm / 1e6);
    int32_t sum = 0;
    int n = 0, t, dry = 0;

    memset(&r, 0, sizeof(r));
    *lo = DAC_SLOTS;
    *hi = 0;
    for (t = 0; t < ms; t++)
    {
        frac += ask;
        len = (frac >> 16) * 4;
        frac &= 0xffff;
        CHECK(len <= DAC_MPS);
        if (!lose || t % lose)
            CHECK(dac_queue(&r, len));
        if (t < DAC_FILL)
            continue;
        for (due += per; left < due; )
        {
            if (dac_take(&r, &len) < 0)
            {
                dry++;
                break;
            }
            left += len / 4;
        }
        sum += dac_filled(&r) - DAC_FILL;
        if (++n == DAC_FB_PACKETS)
        {
            ask = dac_feedback(rate, sum, n);
            sum = n = 0;
        }
        if (t > ms / 2)
        {
            int f = dac_filled(&r);
            *lo = f < *lo ? f : *lo;
            *hi = f > *hi ? f : *hi;
        }
    }
    CHECK(dry == 0);
}

int main(void)
{
    struct dac_ring r;
    uint32_t len;
    uint8_t b[4];
    int i, lo, hi;

    memset(&r, 0, sizeof(r));
    CHECK(dac_take(&r, &len) == -1);
    for (i = 0; i < DAC_SLOTS - 2; i++)
        CHECK(dac_queue(&r, i * 4));
    CHECK(!dac_queue(&r, 4) && dac_filled(&r) == DAC_SLOTS - 2);
    CHECK(dac_take(&r, &len) == 0 && len == 0);
    /* the slot being played is not the one to fill next */
    CHECK(dac_queue(&r, 4) && !dac_queue(&r, 4) && r.wr != 0);
    for (i = 0; i < 1000; i++)
    {
        int s = dac_take(&r, &len);
        CHECK(s == (i + 1) % DAC_SLOTS);
        CHECK(dac_queue(&r, i));
    }

    /* the bytes: 44.1 samples in 16.16 and in 10.14 */
    CHECK(dac_feedback(44100, 0, 32) == 0x2c1999);
    CHECK(dac_fb_encode(b, 0x2c1999, true) == 4);
    CHECK(b[0] == 0x99 && b[1] == 0x19 && b[2] == 0x2c && b[3] == 0);
    CHECK(dac_fb_encode(b, 0x300000, false) == 3);
    CHECK(b[0] == 0 && b[1] == 0 && b[2] == 0x0c);
    CHECK(dac_feedback(48000, 32 * 14, 32) == 47 * 65536);
    CHECK(dac_feedback(48000, -32 * 14, 32) == 49 * 65536);

    /* clocks up to 0.05 % apart, and one packet in 1000 lost */
    for (i = -500; i <= 500; i += 100)
    {
        loop(44100, i, 60000, 0, &lo, &hi);
        CHECK(lo >= DAC_FILL - 4 && hi <= DAC_FILL + 4);
        loop(48000, i, 60000, 0, &lo, &hi);
        CHECK(lo >= DAC_FILL - 4 && hi <= DAC_FILL + 4);
        loop(44100, i, 60000, 1000, &lo, &hi);
        CHECK(lo >= DAC_LOW);
    }

    /* the volume: never above the player's, 6 dB a half, falling */
    CHECK(dac_amp(0) == 0x10000 && dac_amp(500) == 0x10000);
    CHECK(dac_amp(-1541) == 0x8000 && dac_amp(DAC_VOL_MIN) == 0);
    for (i = 0; i > DAC_VOL_MIN; i -= 16)
        CHECK(dac_amp(i - 16) <= dac_amp(i));

    printf("usbdac: %d checks, %d failed\n", checks, bad);
    return bad != 0;
}
