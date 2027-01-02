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
/* Host test of the rules of 2048, Minesweeper and Snake */
#include <stdio.h>
#include <string.h>
#include "tiles/tiles_core.h"
#include "mines/mines_core.h"
#include "snake/snake_core.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void tiles(void)
{
    struct tl_game g = { 0 };
    uint32_t r = 12345;
    int i;

    memcpy(g.cell[0], (uint8_t[]){ 1, 1, 1, 1 }, 4);
    CHECK(tl_move(&g, TL_LEFT));
    CHECK(g.cell[0][0] == 2 && g.cell[0][1] == 2 && !g.cell[0][2]);
    CHECK(g.score == 8);
    CHECK(tl_move(&g, TL_RIGHT) && g.cell[0][3] == 3 && !g.cell[0][0]);
    CHECK(!tl_move(&g, TL_RIGHT) && !tl_move(&g, TL_UP));
    CHECK(tl_move(&g, TL_DOWN) && g.cell[3][3] == 3);
    memset(&g, 0, sizeof(g));           /* 4 2 2: not all three at once */
    memcpy(g.cell[1], (uint8_t[]){ 2, 1, 1, 0 }, 4);
    CHECK(tl_move(&g, TL_LEFT) && g.cell[1][0] == 2 && g.cell[1][1] == 2);
    tl_new(&g, 99, 7777);
    for (i = 0; i < 100000 && !tl_over(&g); i++)
    {
        r = r * 1103515245u + 12345;
        if (tl_move(&g, (r >> 16) & 3))
            CHECK(tl_spawn(&g, r));
        CHECK(tl_valid(&g));
    }
    CHECK(tl_over(&g));
}

static void mines(void)
{
    uint32_t s;

    for (s = 1; s < 400; s++)
    {
        struct mn_game g;
        int i, first = (int)(s * 37 % (MN_W * MN_H)), n = 0;

        mn_new(&g, 15 + s % 14);
        CHECK(mn_valid(&g));
        CHECK(mn_open(&g, first, s * 2654435761u));
        CHECK(g.phase != MN_LOST && mn_around(&g, first, MN_MINE) == 0);
        for (i = 0; i < MN_W * MN_H; i++)
            n += g.cell[i] & MN_MINE;
        CHECK(n == g.mines && mn_valid(&g));
        for (i = 0; i < MN_W * MN_H && g.phase == MN_PLAY; i++)
            if (!(g.cell[i] & (MN_MINE | MN_OPEN)))
                CHECK(mn_open(&g, i, 0));
        CHECK(g.phase == MN_WON);
    }
    {
        struct mn_game g;
        int i = 0;

        mn_new(&g, 15);
        mn_open(&g, 0, 5);
        while (!(g.cell[i] & MN_MINE))
            i++;
        CHECK(mn_flag(&g, i) && mn_left(&g) == 14 && !mn_open(&g, i, 0));
        CHECK(mn_flag(&g, i) && mn_open(&g, i, 0) && g.phase == MN_LOST);
        CHECK(!mn_flag(&g, i) && !mn_open(&g, 3, 0));
    }
}

static void snake(void)
{
    struct sn_game g;
    uint32_t r = 7;
    int i, ate = 0;

    sn_new(&g, 3);
    CHECK(sn_valid(&g) && g.len == 4);
    for (i = 0; i < SN_W && sn_step(&g, 1) != SN_DIED; i++)
        ;
    CHECK(g.over && i < SN_W);          /* the wall */
    sn_new(&g, SN_N - 1);               /* a tight circle is safe at 4 */
    for (i = 0; i < 12; i++)
    {
        sn_turn(&g, 1);
        CHECK(sn_step(&g, 1) == SN_MOVED);
    }
    sn_turn(&g, 1); sn_turn(&g, -1); sn_turn(&g, 1);
    CHECK(g.queued == 2);
    sn_new(&g, 0);                      /* up and down every cell */
    for (i = 0; i < 200000 && !g.over; i++)
    {
        int at = sn_cell(&g, 0), x = at % SN_W, y = at / SN_W, want;

        want = x == 0 ? (y > 0 ? SN_UP : SN_RIGHT)
             : y % 2 == 0 ? (x < SN_W - 1 ? SN_RIGHT : SN_DOWN)
             : x > 1 || y == SN_H - 1 ? SN_LEFT : SN_DOWN;
        if (((want - g.dir) & 3) == 2)
            want = (want + 1) & 3;
        if (want != g.dir)
            sn_turn(&g, ((want - g.dir) & 3) == 1 ? 1 : -1);
        r = r * 1103515245u + 12345;
        ate += sn_step(&g, r >> 8) == SN_ATE;
        CHECK(sn_valid(&g));
    }
    CHECK(ate > 20 && g.len == 4 + ate);
}

int main(void)
{
    tiles();
    mines();
    snake();
    printf("boardgames: %d/%d checks passed\n", checks - fails, checks);
    return fails != 0;
}
