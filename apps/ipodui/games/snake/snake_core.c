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
#include "snake_core.h"

int sn_cell(const struct sn_game *g, int i)
{
    return g->body[(g->head + SN_N - i) % SN_N];
}

static bool on_snake(const struct sn_game *g, int cell, int n)
{
    int i;

    for (i = 0; i < n; i++)
        if (sn_cell(g, i) == cell)
            return true;
    return false;
}

static void feed(struct sn_game *g, uint32_t rnd)
{
    int k = (int)(rnd % SN_N), i;

    for (i = 0; i < SN_N && on_snake(g, k, g->len); i++)
        k = (k + 1) % SN_N;
    g->food = (uint8_t)k;
}

void sn_new(struct sn_game *g, uint32_t rnd)
{
    int i;

    memset(g, 0, sizeof(*g));
    g->dir = SN_RIGHT;
    g->len = 4;
    g->head = 3;
    for (i = 0; i < 4; i++)
        g->body[i] = (uint8_t)(SN_H / 2 * SN_W + 4 + i);
    feed(g, rnd);
}

void sn_turn(struct sn_game *g, int way)
{
    if (g->queued >= 2 || !way)
        return;
    g->turns |= (uint8_t)((way > 0 ? 1 : 3) << (2 * g->queued));
    g->queued++;
}

int sn_step(struct sn_game *g, uint32_t rnd)
{
    int at = sn_cell(g, 0), x = at % SN_W, y = at / SN_W;
    bool ate;

    if (g->over)
        return SN_DIED;
    if (g->queued)
    {
        g->dir = (uint8_t)((g->dir + (g->turns & 3)) & 3);
        g->turns >>= 2;
        g->queued--;
    }
    x += g->dir == SN_RIGHT ? 1 : g->dir == SN_LEFT ? -1 : 0;
    y += g->dir == SN_DOWN ? 1 : g->dir == SN_UP ? -1 : 0;
    at = y * SN_W + x;
    /* the tail's end moves away, so its cell is free */
    if (x < 0 || x >= SN_W || y < 0 || y >= SN_H
        || on_snake(g, at, g->len - 1))
    {
        g->over = 1;
        return SN_DIED;
    }
    ate = at == g->food;
    g->head = (uint16_t)((g->head + 1) % SN_N);
    g->body[g->head] = (uint8_t)at;
    if (!ate)
        return SN_MOVED;
    g->len++;
    if (g->len >= SN_N)
        g->over = 1;                    /* the whole field */
    else
        feed(g, rnd);
    return SN_ATE;
}

bool sn_valid(const struct sn_game *g)
{
    int i;

    if (g->dir > SN_LEFT || g->len < 4 || g->len > SN_N || g->head >= SN_N
        || g->queued > 2 || g->food >= SN_N)
        return false;
    for (i = 0; i < g->len; i++)
        if (sn_cell(g, i) >= SN_N)
            return false;
    return true;
}
