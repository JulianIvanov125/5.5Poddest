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
#ifndef MINES_CORE_H
#define MINES_CORE_H
#include <stdint.h>
#include <stdbool.h>
/* Minesweeper's rules. Pure; tests/boardgames. */
#define MN_W 15
#define MN_H 9
enum { MN_MINE = 1, MN_OPEN = 2, MN_FLAG = 4 };
enum { MN_NEW, MN_PLAY, MN_WON, MN_LOST };
struct mn_game {
    uint8_t phase, mines, at, pad;
    uint32_t ms;                        /* played */
    uint8_t cell[MN_W * MN_H];
};
void mn_new(struct mn_game *g, int mines);
int  mn_around(const struct mn_game *g, int i, int bits);
/* Opens a cell; a number with its mines flagged opens what is round it. The
 * first is never a mine: they are laid then, by the seed. */
bool mn_open(struct mn_game *g, int i, uint32_t seed);
bool mn_flag(struct mn_game *g, int i);
int  mn_left(const struct mn_game *g);  /* mines less flags */
bool mn_valid(const struct mn_game *g);
#endif
