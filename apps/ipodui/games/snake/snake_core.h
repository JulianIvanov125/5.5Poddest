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
#ifndef SNAKE_CORE_H
#define SNAKE_CORE_H
#include <stdint.h>
#include <stdbool.h>
/* Snake's rules. Pure; tests/boardgames. */
#define SN_W 19
#define SN_H 12
#define SN_N (SN_W * SN_H)
enum { SN_UP, SN_RIGHT, SN_DOWN, SN_LEFT };
enum { SN_MOVED, SN_ATE, SN_DIED };
struct sn_game {
    uint8_t dir, over, turns, food;     /* turns: 2 bits each, first low */
    uint16_t len, head;                 /* head: its place in body[] */
    uint8_t queued, pad[3];
    uint8_t body[SN_N];                 /* a ring of cells */
};
void sn_new(struct sn_game *g, uint32_t rnd);
void sn_turn(struct sn_game *g, int way);       /* +1 right, -1 left */
int  sn_cell(const struct sn_game *g, int i);   /* 0: the head */
int  sn_step(struct sn_game *g, uint32_t rnd);
bool sn_valid(const struct sn_game *g);
#endif
