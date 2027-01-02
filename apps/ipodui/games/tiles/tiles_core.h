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
#ifndef TILES_CORE_H
#define TILES_CORE_H
#include <stdint.h>
#include <stdbool.h>
/* The rules of 2048: equal tiles pushed together become one of twice the
 * value. Pure; tests/boardgames. */
#define TL_N 4
enum { TL_UP, TL_RIGHT, TL_DOWN, TL_LEFT };
struct tl_game {
    uint32_t score;
    uint8_t  cell[TL_N][TL_N];          /* the power of two, 0: empty */
};
bool tl_move(struct tl_game *g, int dir);       /* false: nothing moved */
bool tl_spawn(struct tl_game *g, uint32_t rnd); /* a 2, or one in ten a 4 */
bool tl_over(const struct tl_game *g);
void tl_new(struct tl_game *g, uint32_t rnd1, uint32_t rnd2);
bool tl_valid(const struct tl_game *g);
#endif
