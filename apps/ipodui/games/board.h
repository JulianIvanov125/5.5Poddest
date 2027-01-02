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
/* What the three board games share (2048, Minesweeper, Snake): the pause
 * menu, a bevelled tile, the line over the board and the Game Over panel. */
#ifndef IPODUI_BOARD_H
#define IPODUI_BOARD_H
#include "ipodui/sdk/sdk.h"

#define C_BACK    SDK_RGB(0x24, 0x2a, 0x36)
#define C_LABEL   SDK_RGB(0x8c, 0x96, 0xa6)
#define C_VALUE   SDK_RGB(0xf2, 0xf4, 0xf8)
#define C_PANEL   SDK_RGB(0x1c, 0x22, 0x2e)
#define C_PANLN   SDK_RGB(0x9a, 0xa4, 0xb4)
#define C_GOLD    SDK_RGB(0xff, 0xc8, 0x2a)

/* Exit is the SDK's row: it runs the graceful exit itself */
static const uint16_t bd_rows[] = { SDK_STR_RESUME, SDK_STR_NEW_GAME,
                                    SDK_STR_SETTINGS, SDK_STR_EXIT };
static const struct sdk_menu bd_pause = { 4, bd_rows, 0 };
static const uint16_t bd_rows_plain[] = { SDK_STR_RESUME, SDK_STR_NEW_GAME,
                                          SDK_STR_EXIT };
static const struct sdk_menu bd_pause_plain = { 3, bd_rows_plain, 0 };
enum { BD_RESUME, BD_NEW, BD_SETTINGS };

static inline sdk_px bd_shade(sdk_px c, int t)
{
    int r = (c >> 11) << 3, g = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
    int to = t > 0 ? 255 : 0, k = t > 0 ? t : -t;

    r += (to - r) * k / 256;
    g += (to - g) * k / 256;
    b += (to - b) * k / 256;
    return SDK_RGB(r, g, b);
}

/* A tile with a lit top and left edge and a shaded foot */
static inline void bd_tile(struct sdk_ctx *c, int x, int y, int w, int h,
                           sdk_px col)
{
    sdk_fill(c, x, y, w, h, col);
    sdk_fill(c, x, y, w, 1, bd_shade(col, 90));
    sdk_fill(c, x, y, 1, h, bd_shade(col, 60));
    sdk_fill(c, x, y + h - 1, w, 1, bd_shade(col, -90));
    sdk_fill(c, x + w - 1, y, 1, h, bd_shade(col, -70));
}

/* A word and its number; returns the x after them */
static inline int bd_count(struct sdk_ctx *c, int x, int y, int word, int n)
{
    x += sdk_text(c, x, y, word, SDK_FONT_SMALL, C_LABEL) + 6;
    return x + sdk_text_num(c, x, y, n, SDK_FONT_SMALL, C_VALUE);
}

static inline void bd_over(struct sdk_ctx *c, int word, int score)
{
    int w = 180, h = 56, x = (SDK_LCD_W - w) / 2, y = 106, tw;

    sdk_fill(c, x, y, w, h, C_PANLN);
    sdk_fill(c, x + 1, y + 1, w - 2, h - 2, C_PANEL);
    tw = sdk_text_width(c, word, SDK_FONT_LIST);
    sdk_text(c, x + (w - tw) / 2, y + 8, word, SDK_FONT_LIST, C_VALUE);
    tw = sdk_num_width(c, score, SDK_FONT_LIST);
    sdk_text_num(c, x + (w - tw) / 2, y + 30, score, SDK_FONT_LIST, C_GOLD);
    sdk_dirty(c, y, h);
}
#endif
