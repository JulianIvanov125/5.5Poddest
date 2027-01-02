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
/* 2048 on the SDK (Class A). MENU, PLAY, PREV and NEXT push the tiles up,
 * down, left and right (SDK_LONGMENU_KEYS); SELECT opens the pause menu,
 * and under it, or over a finished game, the buttons are the firmware's.
 * Nothing is drawn while nothing is pressed. */
#include "ipodui/games/board.h"
#include "lang.h"
#include "tiles_core.h"

enum { TS_NAME, TS_SCORE, TS_BEST, TS_OVER, TS__N };
static const uint16_t ts_lang[TS__N] = {
    LANG_IPODUI_X_TILES, LANG_IPODUI_X_G_SCORE, LANG_IPODUI_X_G_BEST,
    LANG_IPODUI_X_G_GAME_OVER };
static const struct sdk_strings ts_strings = { TS__N, ts_lang };

#define CELL    44
#define STEP    48
#define BX      120
#define BY      40
#define DIAL_X  52                      /* the cross's middle */
#define DIAL_Y  172
#define C_ARROW SDK_RGB(0x58, 0x62, 0x74)

struct ts_save { uint8_t ver, dir, pad[2]; uint32_t best; struct tl_game g; };

static struct ts_save *sv;
static int ay;

static const uint8_t tile_rgb[12][3] = {
    { 0x38, 0x40, 0x50 }, { 0xe6, 0xe0, 0xd4 }, { 0xe8, 0xd4, 0xa8 },
    { 0xf0, 0xa8, 0x60 }, { 0xf0, 0x88, 0x48 }, { 0xee, 0x68, 0x48 },
    { 0xe4, 0x48, 0x30 }, { 0xea, 0xc8, 0x58 }, { 0xe8, 0xc0, 0x40 },
    { 0xe4, 0xb4, 0x28 }, { 0x58, 0xb8, 0x70 }, { 0x38, 0x90, 0xe0 },
};

/* the four buttons as they lie on the wheel, the last move lit */
static void draw_arrow(struct sdk_ctx *c)
{
    int i, d;

    for (d = 0; d < 4; d++)
    {
        sdk_px col = d == sv->dir ? C_GOLD : C_ARROW;

        for (i = 0; i < 10; i++)        /* the point first */
        {
            int w = 2 * i + 1;

            if (d == TL_UP)
                sdk_fill(c, DIAL_X - i, DIAL_Y - 30 + i, w, 1, col);
            else if (d == TL_DOWN)
                sdk_fill(c, DIAL_X - i, DIAL_Y + 30 - i, w, 1, col);
            else if (d == TL_LEFT)
                sdk_fill(c, DIAL_X - 30 + i, DIAL_Y - i, 1, w, col);
            else
                sdk_fill(c, DIAL_X + 30 - i, DIAL_Y - i, 1, w, col);
        }
    }
    sdk_fill(c, DIAL_X - 5, DIAL_Y - 6, 4, 13, C_ARROW);    /* pause */
    sdk_fill(c, DIAL_X + 2, DIAL_Y - 6, 4, 13, C_ARROW);
    sdk_dirty(c, DIAL_Y - 30, 61);
}

static void draw_board(struct sdk_ctx *c)
{
    int r, k;

    sdk_fill(c, 0, ay, BX - 8, 110, C_BACK);
    sdk_text(c, 14, 44, TS_SCORE, SDK_FONT_SMALL, C_LABEL);
    sdk_text_num(c, 14, 58, (int32_t)sv->g.score, SDK_FONT_LIST, C_VALUE);
    sdk_text(c, 14, 86, TS_BEST, SDK_FONT_SMALL, C_LABEL);
    sdk_text_num(c, 14, 100, (int32_t)sv->best, SDK_FONT_LIST, C_VALUE);
    for (r = 0; r < TL_N; r++)
        for (k = 0; k < TL_N; k++)
        {
            int v = sv->g.cell[r][k], x = BX + k * STEP, y = BY + r * STEP;
            const uint8_t *p = tile_rgb[v < 12 ? v : 11];
            sdk_px col = SDK_RGB(p[0], p[1], p[2]);

            if (!v)
            {
                sdk_fill(c, x, y, CELL, CELL, col);
                continue;
            }
            bd_tile(c, x, y, CELL, CELL, col);
            sdk_text_num(c, x + (CELL - sdk_num_width(c, 1 << v,
                                                      SDK_FONT_LIST)) / 2,
                         y + 14, 1 << v, SDK_FONT_LIST,
                         v < 3 ? SDK_RGB(0x40, 0x3c, 0x38) : 0xffff);
        }
    sdk_dirty(c, ay, SDK_LCD_H - ay);
    if (tl_over(&sv->g))
        bd_over(c, TS_OVER, (int)sv->g.score);
}

static void draw_all(struct sdk_ctx *c)
{
    sdk_fill(c, 0, ay, SDK_LCD_W, SDK_LCD_H - ay, C_BACK);
    draw_arrow(c);
    draw_board(c);
}

static void new_game(struct sdk_ctx *c)
{
    uint32_t a = sdk_rand32(c), b = sdk_rand32(c);

    tl_new(&sv->g, a, b);
    sdk_state_commit(c, sizeof(*sv));
    sdk_log(c, "new%s", "");
}

/* the four buttons are the moves, but not over a finished game */
static void set_keys(struct sdk_ctx *c)
{
    sdk_long_menu(c, tl_over(&sv->g) ? SDK_LONGMENU_EXIT : SDK_LONGMENU_KEYS);
}

static int ts_init(struct sdk_ctx *c)
{
    int x, w, h;
    uint16_t len;

    sdk_area(c, &x, &ay, &w, &h);
    sv = sdk_state(c, &len);
    if (!sv)
        return SDK_E_NOMEM;
    if (len != sizeof(*sv) || sv->ver != 1 || !tl_valid(&sv->g)
        || sv->dir > TL_LEFT)
    {
        memset(sv, 0, sizeof(*sv));
        sv->ver = 1;
        new_game(c);
    }
    set_keys(c);
    return SDK_OK;
}

static void move(struct sdk_ctx *c, int dir)
{
    if (tl_over(&sv->g))
        return;
    if (sv->dir != dir)
    {
        sv->dir = (uint8_t)dir;
        draw_arrow(c);
    }
    if (!tl_move(&sv->g, dir))
        return;
    tl_spawn(&sv->g, sdk_rand32(c));
    if (sv->g.score > sv->best)
        sv->best = sv->g.score;
    sdk_state_commit(c, sizeof(*sv));
    if (tl_over(&sv->g))
        sdk_log(c, "over score=%u", (unsigned)sv->g.score);
    draw_board(c);
}

static int ts_step(struct sdk_ctx *c, const struct sdk_input *in,
                   uint32_t now_ms)
{
    int i;

    (void)now_ms;
    if (in->menu_pick == BD_NEW)
    {
        new_game(c);
        draw_all(c);
    }
    for (i = 0; i < in->n && !sdk_menu_is_open(c); i++)
    {
        const struct sdk_btn_ev *e = &in->ev[i];

        if (e->kind == SDK_IN_PRESS && e->btn != SDK_BTN_SELECT)
            move(c, e->btn == SDK_BTN_MENU ? TL_UP
                  : e->btn == SDK_BTN_PLAY ? TL_DOWN
                  : e->btn == SDK_BTN_PREV ? TL_LEFT : TL_RIGHT);
        else if (e->kind == SDK_IN_LONG && e->btn == SDK_BTN_MENU)
            sdk_menu_open(c, &bd_pause_plain);
        else if (e->kind != SDK_IN_RELEASE)     /* its press would pick */
            continue;
        else if (tl_over(&sv->g))
        {
            new_game(c);
            draw_all(c);                /* the panel lay over it all */
        }
        else
            sdk_menu_open(c, &bd_pause_plain);
    }
    set_keys(c);
    return SDK_IDLE;
}

static bool ts_back(struct sdk_ctx *c)
{
    if (sdk_menu_is_open(c))
        return false;
    sdk_menu_open(c, &bd_pause_plain);
    return true;
}

static void ts_suspend(struct sdk_ctx *c, enum sdk_why why)
{
    (void)why;
    sdk_state_commit(c, sizeof(*sv));
}

SDK_DESC_A(tiles, 3072, 128, 64, MOD_EXIT_GRACEFUL, 200);
SDK_GAME(tiles, ts_strings) = {
    .init = ts_init, .step = ts_step, .back = ts_back,
    .suspend = ts_suspend, .resume = draw_all, .exit = ts_suspend,
};
