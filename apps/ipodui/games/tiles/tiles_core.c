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
#include "tiles_core.h"

/* Cell k of line i, counted from the edge the tiles go to */
static uint8_t *at(struct tl_game *g, int dir, int i, int k)
{
    switch (dir)
    {
        case TL_UP:    return &g->cell[k][i];
        case TL_DOWN:  return &g->cell[TL_N - 1 - k][i];
        case TL_LEFT:  return &g->cell[i][k];
        default:       return &g->cell[i][TL_N - 1 - k];
    }
}

bool tl_move(struct tl_game *g, int dir)
{
    bool moved = false;
    int i, k;

    for (i = 0; i < TL_N; i++)
    {
        uint8_t line[TL_N] = { 0 };
        bool joined = false;
        int n = 0;

        for (k = 0; k < TL_N; k++)
        {
            uint8_t v = *at(g, dir, i, k);

            if (!v)
                continue;
            if (n > 0 && line[n - 1] == v && !joined)
            {
                line[n - 1]++;
                g->score += 1u << line[n - 1];
                joined = true;          /* a new tile joins no other now */
            }
            else
            {
                line[n++] = v;
                joined = false;
            }
        }
        for (k = 0; k < TL_N; k++)
        {
            moved |= *at(g, dir, i, k) != line[k];
            *at(g, dir, i, k) = line[k];
        }
    }
    return moved;
}

bool tl_spawn(struct tl_game *g, uint32_t rnd)
{
    uint8_t *c = &g->cell[0][0];
    int i, n = 0, k;

    for (i = 0; i < TL_N * TL_N; i++)
        n += !c[i];
    if (!n)
        return false;
    k = (rnd >> 8) % n;
    for (i = 0; i < TL_N * TL_N; i++)
        if (!c[i] && k-- == 0)
            c[i] = (rnd & 0xff) < 26 ? 2 : 1;
    return true;
}

bool tl_over(const struct tl_game *g)
{
    int r, k;

    for (r = 0; r < TL_N; r++)
        for (k = 0; k < TL_N; k++)
            if (!g->cell[r][k]
                || (r + 1 < TL_N && g->cell[r][k] == g->cell[r + 1][k])
                || (k + 1 < TL_N && g->cell[r][k] == g->cell[r][k + 1]))
                return false;
    return true;
}

void tl_new(struct tl_game *g, uint32_t rnd1, uint32_t rnd2)
{
    memset(g, 0, sizeof(*g));
    tl_spawn(g, rnd1);
    tl_spawn(g, rnd2);
}

bool tl_valid(const struct tl_game *g)
{
    int r, k, n = 0;

    for (r = 0; r < TL_N; r++)
        for (k = 0; k < TL_N; k++)
        {
            n += g->cell[r][k] != 0;
            if (g->cell[r][k] > 17)
                return false;
        }
    return n > 0;
}
