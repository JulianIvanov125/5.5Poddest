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

/* The stages wide.c and tape.c themselves, with the DSP core stubbed */
#include "../../lib/rbcodec/dsp/wide.c"
#include "../../lib/rbcodec/dsp/tape.c"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define FS 44100
#define N  (FS * 4)
#define ONE (1 << 28)

static int bad, checks, locked;
static bool pga_on[PGA_NUM_GAINS];
static bool on[2];

#define T(c) do { checks++; if (!(c)) { bad++; \
    printf("FAIL %d %s\n", __LINE__, #c); } } while (0)

unsigned int dsp_get_output_frequency(struct dsp_config *d)
{ (void)d; return FS; }
struct dsp_config *dsp_get_config(enum dsp_ids id) { (void)id; return NULL; }
void dsp_proc_activate(struct dsp_config *d, enum dsp_proc_ids id, bool a)
{ (void)d; (void)id; (void)a; }
bool dsp_proc_active(struct dsp_config *d, enum dsp_proc_ids id)
{ (void)d; (void)id; return true; }
void dsp_xcore_lock(void) { locked++; }
void dsp_xcore_unlock(void) { locked--; }
void pga_set_gain(enum pga_gain_ids id, int32_t g) { (void)id; (void)g; }
void pga_enable_gain(enum pga_gain_ids id, bool e) { pga_on[id] = e; }
/* hundredths of a dB to Q24, as replaygain.c */
long get_replaygain_int(long g)
{ return pow(10, MAX(-4800, MIN(1700, g)) / 2000.0) * (1 << 24); }

static struct dsp_proc_entry ent[2];
void dsp_proc_enable(struct dsp_config *d, enum dsp_proc_ids id, bool e)
{
    int k = id == DSP_PROC_TAPE;

    T(locked == 1);             /* never without the cores' lock */
    if (e && k)
        tape_configure(&ent[1], d, DSP_PROC_INIT, on[1]);
    else if (e)
        wide_configure(&ent[0], d, DSP_PROC_INIT, on[0]);
    on[k] = e;
}

static int32_t in[2][N], out[2][N];

static void run(int k, int block, unsigned int channels)
{
    struct dsp_buffer b = { 0 }, *p = &b;
    static const struct sample_format f0;
    struct sample_format f = f0;

    f.num_channels = channels;
    f.frac_bits = 28;
    f.output_scale = 28 + 1 - 16;
    f.frequency = FS;
    memcpy(out, in, sizeof(out));
    if (k)
    {
        tape_configure(&ent[1], NULL, DSP_FLUSH, 0);
        tape_configure(&ent[1], NULL, DSP_PROC_NEW_FORMAT, (intptr_t)&f);
    }
    else
        wide_configure(&ent[0], NULL, DSP_FLUSH, 0);
    for (int i = 0; i < N; i += block)
    {
        b.remcount = MIN(block, N - i);
        b.p32[0] = out[0] + i;
        b.p32[1] = out[1] + i;
        b.format = f;
        ent[k].process(&ent[k], &p);
    }
}

static double rms(const int32_t *x, int from, int to)
{
    double s = 0;
    for (int i = from; i < to; i++)
        s += (double)x[i] / ONE * ((double)x[i] / ONE);
    return sqrt(s / (to - from));
}

static double peak(void)
{
    double m = 0;
    for (int c = 0; c < 2; c++)
        for (int i = 0; i < N; i++)
            m = fmax(m, fabs((double)out[c][i] / ONE));
    return m;
}

static void sine(double hz, double l, double r)
{
    for (int i = 0; i < N; i++)
    {
        double v = sin(2 * M_PI * hz * i / FS) * ONE;
        in[0][i] = (int32_t)(v * l);
        in[1][i] = (int32_t)(v * r);
    }
}

int main(void)
{
    static int32_t ref[2][N];

    for (int lv = WIDE_LIGHT; lv < WIDE_NUM_LEVELS; lv++)
    {
        double cut = pow(10, -wide_levels[lv].precut / 2000.0), a, m = 0;

        dsp_wide_enable(lv);
        T(on[0] && pga_on[PGA_WIDE_PRECUT] && !locked);
        sine(440, .9, .9);              /* the middle stays as it was */
        run(0, 512, 2);
        T(!memcmp(in, out, sizeof(in)));
        sine(440, .9, 0);               /* one side reaches the other */
        run(0, 512, 2);
        T((a = rms(out[1], FS, N)) > .02 && a < .5);
        for (int hz = 50; hz < 8000; hz = hz * 5 / 4)
        {
            sine(hz, 1, 0);
            run(0, 512, 2);
            m = fmax(m, peak());
        }
        T(m * cut <= 1.001);            /* never past full scale */
        memcpy(ref, out, sizeof(ref));
        run(0, 37, 2);                  /* whatever the blocks */
        T(!memcmp(ref, out, sizeof(ref)));
        printf("surround %d: most %.3f, after the precut %.3f\n", lv, m,
               m * cut);
    }
    dsp_wide_enable(99);
    T(!on[0] && !pga_on[PGA_WIDE_PRECUT]);

    for (int k = TAPE_CASSETTE; k < TAPE_NUM_KINDS; k++)
    {
        double a, n, m = 0, cut = pow(10, -tape_kinds[k].precut / 2000.0);

        dsp_tape_enable(k);
        T(on[1] && pga_on[PGA_TAPE_PRECUT] && !locked);
        memset(in, 0, sizeof(in));      /* silence: its own noise, quiet */
        run(1, 512, 2);
        n = rms(out[0], FS, N);
        T(n < .02);
        sine(1000, .5, .5);             /* the music comes through */
        run(1, 512, 2);
        a = rms(out[0], FS, N) / (.5 / sqrt(2));
        T(a > .6 && a < 1.3);
        run(1, 512, 1);
        T(rms(out[0], FS, N) / (.5 / sqrt(2)) > .6);
        for (int hz = 40; hz < 16000; hz = hz * 3 / 2)
        {
            sine(hz, cut, cut);         /* full scale, its precut taken */
            run(1, 512, 2);
            m = fmax(m, peak());
        }
        T(m < 1.3);
        printf("analog %d: gain %.3f, noise %.1f dB, most %.3f\n", k, a,
               n > 0 ? 20 * log10(n) : -999., m);
    }
    dsp_tape_enable(TAPE_OFF);
    T(!on[1] && !pga_on[PGA_TAPE_PRECUT]);
    printf("effects: %d checks, %d failed\n", checks, bad);
    return bad != 0;
}
