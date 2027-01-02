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
#include <string.h>
#include "mines_core.h"

#define N (MN_W * MN_H)

void mn_new(struct mn_game *g, int mines)
{
    memset(g, 0, sizeof(*g));
    g->mines = (uint8_t)mines;
    g->at = N / 2;
}

static bool next_to(int a, int b)
{
    int dx = a % MN_W - b % MN_W, dy = a / MN_W - b / MN_W;

    return dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1;
}

int mn_around(const struct mn_game *g, int i, int bits)
{
    int k, n = 0;

    for (k = 0; k < N; k++)
        n += k != i && next_to(k, i) && (g->cell[k] & bits);
    return n;
}

static void lay(struct mn_game *g, int first, uint32_t x)
{
    int n = 0;

    x |= 1;
    while (n < g->mines)
    {
        int k;

        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        k = (int)((x >> 3) % N);
        if ((g->cell[k] & MN_MINE) || next_to(k, first))
            continue;
        g->cell[k] |= MN_MINE;
        n++;
    }
    g->phase = MN_PLAY;
}

static void open_one(struct mn_game *g, int i)
{
    bool more = true;
    int k, j;

    if (g->cell[i] & (MN_OPEN | MN_FLAG))
        return;
    g->cell[i] |= MN_OPEN;
    if (g->cell[i] & MN_MINE)
    {
        g->phase = MN_LOST;
        return;
    }
    while (more)                        /* the empty ground opens */
        for (more = false, k = 0; k < N; k++)
        {
            if (!(g->cell[k] & MN_OPEN) || mn_around(g, k, MN_MINE))
                continue;
            for (j = 0; j < N; j++)
                if (next_to(j, k) && !(g->cell[j] & (MN_OPEN | MN_FLAG)))
                {
                    g->cell[j] |= MN_OPEN;
                    more = true;
                }
        }
}

bool mn_open(struct mn_game *g, int i, uint32_t seed)
{
    int k, closed = 0;

    if (g->phase > MN_PLAY || (g->cell[i] & MN_FLAG))
        return false;
    if (g->phase == MN_NEW)
        lay(g, i, seed);
    if (g->cell[i] & MN_OPEN)
    {
        int n = mn_around(g, i, MN_MINE);

        if (!n || mn_around(g, i, MN_FLAG) != n)
            return false;
        for (k = 0; k < N; k++)
            if (next_to(k, i))
                open_one(g, k);
    }
    else
        open_one(g, i);
    for (k = 0; k < N; k++)
        closed += !(g->cell[k] & MN_OPEN);
    if (g->phase == MN_PLAY && closed == g->mines)
        g->phase = MN_WON;
    return true;
}

bool mn_flag(struct mn_game *g, int i)
{
    if (g->phase > MN_PLAY || (g->cell[i] & MN_OPEN))
        return false;
    g->cell[i] ^= MN_FLAG;
    return true;
}

int mn_left(const struct mn_game *g)
{
    int k, n = g->mines;

    for (k = 0; k < N; k++)
        n -= (g->cell[k] & MN_FLAG) != 0;
    return n;
}

bool mn_valid(const struct mn_game *g)
{
    int k, n = 0;

    for (k = 0; k < N; k++)
        n += (g->cell[k] & MN_MINE) != 0;
    return g->phase <= MN_LOST && g->at < N && g->mines >= 5
           && g->mines <= N / 2 && n == (g->phase == MN_NEW ? 0 : g->mines);
}
