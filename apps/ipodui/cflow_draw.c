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
#include "cflow_draw.h"

#define DIST    200             /* the eye from the glass, px */
#define HORIZON 104             /* the scene's row at the eye's height */
#define FLOOR   (CF_FLOOR - HORIZON)
#define SIDE_X  98              /* the first turned cover's middle */
#define STEP_X  25              /* from one turned cover to the next */
#define SIDE_Z  52              /* behind the glass */
#define TURN    72              /* degrees */
#define MIRROR  (CF_H - CF_FLOOR)
#define MIRROR_A 11             /* /32 of the cover at the floor */

/* All three channels at once, room above each (as PictureFlow does) */
#define SPREAD(c)   (((uint32_t)(c) | ((uint32_t)(c) << 16)) & 0x07e0f81fu)
#define UNSPREAD(w) ((np_px)(((w) & 0xf81fu) | (((w) >> 16) & 0x07e0u)))
#define ROUND       0x02008010u

static inline uint32_t lerp(uint32_t a, uint32_t b, unsigned f)
{
    return ((a * (32 - f) + b * f + ROUND) >> 5) & 0x07e0f81fu;
}

/* sin of 0..90 degrees by 5, in CF_ONE */
static int sine(int deg256)             /* degrees * 256 */
{
    static const short t[] = { 0, 89, 178, 265, 350, 433, 512, 587, 658,
        724, 784, 839, 887, 928, 962, 989, 1008, 1020, 1024, 1024 };
    int i = deg256 / 1280, f = deg256 % 1280;

    return t[i] + (t[i + 1] - t[i]) * f / 1280;
}

void cf_tex_composed(np_px *tex, const np_px *comp)
{
    const int hl = NP_SLANT_BOT_L - NP_SLANT_TOP_L + 1;
    const int hr = NP_SLANT_BOT_R - NP_SLANT_TOP_R + 1;
    int u, v;

    for (u = 0; u < CF_TEX; u++)
    {
        /* the slant's column that shows this one (np_slant_u256(),
         * the other way round), in 1/32 px */
        int b2 = (2 * u + 1) * NP_SLANT_BOX;            /* / (2 TEX) */
        int num = b2 * (NP_SLANT_W - 1) * hl / (2 * CF_TEX) * 32;
        int den = NP_SLANT_BOX * hr + b2 * (hl - hr) / (2 * CF_TEX);
        int c = num / den, f, y, step;
        const np_px *p;

        if (c > (NP_SLANT_W - 2) * 32)
            c = (NP_SLANT_W - 2) * 32;
        f = c & 31;
        c >>= 5;
        step = np_slant_h256(c) * 256 / CF_TEX;         /* 1/65536 px */
        /* the middle of the first row; a sample is a row's middle */
        y = (np_slant_top256(c) - NP_COMPOSED_Y * 256) * 256 + step / 2
            - 32768;
        /* the soft edge rows are part ground: stay inside them */
        for (v = 0; v < CF_TEX; v++, y += step)
        {
            int top = (np_slant_top256(c + 1) >> 8) - NP_COMPOSED_Y + 1;
            int bot = ((np_slant_top256(c + 1) + np_slant_h256(c + 1)) >> 8)
                      - NP_COMPOSED_Y - 3;
            int r = y >> 16, g = (y >> 11) & 31;

            if (r < top)
                r = top, g = 0;
            if (r > bot)
                r = bot, g = 31;
            p = comp + r * NP_COMPOSED_W + c;
            *tex++ = UNSPREAD(lerp(lerp(SPREAD(p[0]), SPREAD(p[1]), f),
                lerp(SPREAD(p[NP_COMPOSED_W]), SPREAD(p[NP_COMPOSED_W + 1]),
                     f), g));
        }
    }
}

void cf_tex_plain(np_px *tex, const np_px *src, int w, int h, np_px bg)
{
    int big = w > h ? w : h, u, v;

    for (u = 0; u < CF_TEX; u++)
        for (v = 0; v < CF_TEX; v++)
        {
            int x = (2 * u + 1) * big / (2 * CF_TEX) - (big - w) / 2;
            int y = (2 * v + 1) * big / (2 * CF_TEX) - (big - h) / 2;

            *tex++ = x < 0 || y < 0 || x >= w || y >= h ? bg
                                                        : src[y * w + x];
        }
}

/* The cover's column under the glass's column xp (from the middle, in
 * CF_ONE): from the cover's middle, in CF_ONE */
static int back(const struct cf_slide *s, int xp)
{
    int num = DIST * (s->x - xp) - (int)((int64_t)xp * s->z / CF_ONE);
    int den = (int)((int64_t)xp * s->sin / CF_ONE) - DIST * s->cos;

    if (den == 0)
        den = -1;
    return (int)((int64_t)num * CF_ONE / den);
}

static int glass(const struct cf_slide *s, int xs)
{
    int far = DIST * CF_ONE + s->z + xs * s->sin;

    if (far < CF_ONE)
        far = CF_ONE;
    return (int)((int64_t)DIST * CF_ONE * (s->x + xs * s->cos) / far);
}

bool cf_place(struct cf_slide *s, const np_px *tex, int at, int spin)
{
    int far = at < 0 ? -at : at;
    int turn = far < CF_ONE ? far : CF_ONE;
    int a, b, deg;

    s->tex = tex;
    /* the way from the front to the side; then a step a cover */
    s->x = SIDE_X * turn + STEP_X * (far - turn);
    s->z = SIDE_Z * turn;
    deg = TURN * turn / 4;
    if (spin && far < CF_ONE)
    {
        deg += (90 * 256 - deg) * spin / CF_ONE;
        s->z += SIDE_Z * spin;          /* clear of the scene's top */
    }
    s->sin = sine(deg);
    s->cos = sine(90 * 256 - deg);
    if (at > 0)
        s->sin = -s->sin;
    else
        s->x = -s->x;
    a = glass(s, -CF_TEX / 2) + CF_W / 2 * CF_ONE;
    b = glass(s, CF_TEX / 2) + CF_W / 2 * CF_ONE;
    /* the columns whose middle it covers */
    s->x0 = (a + CF_ONE / 2 - 1) >> 10;
    s->x1 = (b + CF_ONE / 2 - 1) >> 10;
    if (s->x0 < 0)
        s->x0 = 0;
    if (s->x1 > CF_W)
        s->x1 = CF_W;
    return s->x0 < s->x1;
}

static int tex_col(int xs)
{
    int c = (xs + CF_TEX / 2 * CF_ONE) >> 10;

    return c < 0 ? 0 : c >= CF_TEX ? CF_TEX - 1 : c;
}

/* One column of cover s and its mirror image into col (CF_H rows, a
 * strip apart), where ground is */
static void column(const struct cf_slide *s, int x, np_px *col, uint32_t bg,
                   bool smooth)
{
    int xp = (2 * (x - CF_W / 2) + 1) * (CF_ONE / 2);
    int xs = back(s, xp), c = tex_col(xs);
    /* rows of the cover to a row of the glass, 16.16 */
    int64_t far = (int64_t)DIST * CF_ONE + s->z
                  + (int64_t)(xs / 8) * s->sin / 128;
    int step = (int)(far * 64 / DIST);
    int foot, head, y, y0, y1, v, i;
    const np_px *t[4];
    int cols = 1, ends;

    if (step < 4096)
        step = 4096;
    /* the cover's foot and head on the glass, 24.8 */
    foot = HORIZON * 256 + (int)(((int64_t)FLOOR << 24) / step);
    head = foot - (int)(((int64_t)CF_TEX << 24) / step);
    y0 = (head + 127) >> 8;
    y1 = (foot + 127) >> 8;
    if (y0 < 0)
        y0 = 0;
    if (y1 > CF_H)
        y1 = CF_H;
    t[0] = s->tex + c * CF_TEX;
    if (smooth && s->sin)
    {
        /* the columns between this pixel's edges */
        int a = tex_col(back(s, xp - CF_ONE / 2));
        int b = tex_col(back(s, xp + CF_ONE / 2));

        for (i = 0; i < 4; i++)
            t[i] = s->tex + (a + ((b - a) * (2 * i + 1) >> 3)) * CF_TEX;
        cols = 4;
    }
    /* from the head's edge to the middle of row y0 */
    v = (int)(((int64_t)(y0 * 256 + 128 - head) * step) >> 8);
    ends = CF_TEX * 65536 - 1;
    if (cols == 1)
    {
        const np_px *p = t[0];

        for (y = y0; y < y1; y++, v += step)
            col[y * CF_STRIP] = p[(v > ends ? ends : v) >> 16];
    }
    else
        for (y = y0; y < y1; y++, v += step)
        {
            int w = v - 32768, r, f;
            uint32_t up = 0, dn = 0;

            if (w < 0)
                w = 0;
            r = w >> 16;
            f = (w >> 11) & 31;
            if (r > CF_TEX - 2)
                r = CF_TEX - 2, f = 31;
            for (i = 0; i < 4; i++)
            {
                up += SPREAD(t[i][r]);  /* two bits more: they fit */
                dn += SPREAD(t[i][r + 1]);
            }
            up = (up + 0x00401002u) >> 2;
            dn = (dn + 0x00401002u) >> 2;
            col[y * CF_STRIP] = UNSPREAD(lerp(up & 0x07e0f81fu,
                                              dn & 0x07e0f81fu, f));
        }
    if (smooth)
    {
        /* the head's edge, by how much of its row it covers */
        int part = (y0 * 256 - head) >> 3;

        if (y0 > 0 && part > 0 && part < 32)
            col[(y0 - 1) * CF_STRIP] = UNSPREAD(lerp(bg,
                                           SPREAD(t[cols / 2][0]), part));
    }
    /* the floor's mirror: the same steps back up from the foot */
    v = (int)(((int64_t)(y1 * 256 + 128 - foot) * step) >> 8);
    if (v < 0)
        v = 0;
    for (y = y1; y < CF_H; y++, v += step)
    {
        int r = CF_TEX - 1 - (v >> 16);
        int a = MIRROR_A * (CF_H - y) / MIRROR;

        if (r < 0 || a <= 0)
            break;
        col[y * CF_STRIP] = UNSPREAD(lerp(bg, SPREAD(t[cols / 2][r]), a));
    }
}

void cf_draw(np_px *dst, int stride, int x0, int x1, const struct cf_slide *s,
             int n, np_px bg, bool smooth, np_px *tmp)
{
    const uint32_t ground = SPREAD(bg);
    int x, i, k, y;

    for (; x0 < x1; x0 += CF_STRIP)
    {
        const np_px *q = tmp;
        np_px *d = dst + x0;

        for (i = 0; i < CF_STRIP * CF_H; i++)
            tmp[i] = bg;
        for (i = 0; i < CF_STRIP; i++)
        {
            x = x0 + i;
            /* a column belongs to the cover nearest to the front */
            for (k = 0; k < n && (x < s[k].x0 || x >= s[k].x1); k++)
                ;
            if (k < n)
                column(&s[k], x, tmp + i, ground, smooth);
        }
        for (y = 0; y < CF_H; y++, d += stride, q += CF_STRIP)
            for (i = 0; i < CF_STRIP; i++)
                d[i] = q[i];
    }
}

int cf_glide(int pos, int to, int ms)
{
    int d = to - pos, a = d < 0 ? -d : d, go;

    if (ms > 100)
        ms = 100;
    /* a quarter of the way every 30 ms, and never slower than a cover
     * in 0.6 s */
    go = a * ms / 120 + ms * CF_ONE / 600 + 1;
    if (go >= a)
        return to;
    return d < 0 ? pos - go : pos + go;
}
