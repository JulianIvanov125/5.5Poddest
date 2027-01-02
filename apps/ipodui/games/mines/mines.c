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
/* Minesweeper on the SDK (Class A). The wheel goes through the cells, the
 * centre button opens one, held it sets a flag or takes it. MENU: the pause
 * menu. Drawn only when something changes. */
#include "ipodui/games/board.h"
#include "lang.h"
#include "mines_core.h"

enum { MS_NAME, MS_LEFT, MS_OVER, MS_WON, MS_LEVEL, MS_EASY, MS_NORMAL,
       MS_HARD, MS_TIME, MS__N };
static const uint16_t ms_lang[MS__N] = {
    LANG_IPODUI_X_MINES, LANG_IPODUI_X_G_MINES, LANG_IPODUI_X_G_GAME_OVER,
    LANG_IPODUI_X_G_WON, LANG_IPODUI_X_G_LEVEL, LANG_IPODUI_X_G_EASY,
    LANG_IPODUI_X_G_NORMAL, LANG_IPODUI_X_G_HARD, LANG_IPODUI_X_G_TIME };
static const struct sdk_strings ms_strings = { MS__N, ms_lang };
static const uint16_t ms_levels[3] = { MS_EASY, MS_NORMAL, MS_HARD };
static const struct sdk_setting ms_set[] = {
    { .label = MS_LEVEL, .kind = SDK_SET_CHOICE, .n = 3, .def = 0,
      .apply = SDK_APPLY_NEXT, .values = ms_levels } };
static const struct sdk_settings ms_settings = { .version = 1, .n = 1,
                                                 .s = ms_set };

#define CELL    20
#define BX      10
#define BY      48

struct ms_save { uint8_t ver, pad[3]; struct mn_game g; };

static struct ms_save *sv;
static int ay;
static uint32_t last_ms;
static bool held;                       /* the press was a flag */

static const uint8_t num_rgb[9][3] = {
    { 0, 0, 0 }, { 0x28, 0x58, 0xe0 }, { 0x18, 0x88, 0x38 },
    { 0xd8, 0x30, 0x28 }, { 0x30, 0x30, 0x98 }, { 0x90, 0x28, 0x20 },
    { 0x18, 0x88, 0x90 }, { 0x20, 0x20, 0x20 }, { 0x70, 0x70, 0x70 } };

static void draw_cell(struct sdk_ctx *c, int i)
{
    int x = BX + i % MN_W * CELL, y = BY + i / MN_W * CELL;
    int v = sv->g.cell[i], n;
    bool show = sv->g.phase == MN_LOST && (v & MN_MINE);

    if (v & MN_OPEN)
    {
        sdk_fill(c, x, y, CELL, CELL, SDK_RGB(0xa8, 0xb0, 0xbc));
        sdk_fill(c, x, y, CELL - 1, CELL - 1,
                 v & MN_MINE ? SDK_RGB(0xe8, 0x40, 0x38)
                             : SDK_RGB(0xd8, 0xdc, 0xe4));
    }
    else
        bd_tile(c, x, y, CELL, CELL, SDK_RGB(0x58, 0x78, 0xa8));
    if (show)
    {
        sdk_fill(c, x + 6, y + 7, 8, 6, SDK_RGB(0x18, 0x18, 0x20));
        sdk_fill(c, x + 7, y + 6, 6, 8, SDK_RGB(0x18, 0x18, 0x20));
        sdk_fill(c, x + 8, y + 8, 2, 2, 0xffff);
    }
    else if (v & MN_FLAG)
    {
        sdk_fill(c, x + 7, y + 4, 1, 12, SDK_RGB(0x20, 0x20, 0x28));
        for (n = 0; n < 4; n++)
            sdk_fill(c, x + 8, y + 4 + n, 7 - 2 * n + 1, 1,
                     SDK_RGB(0xff, 0x48, 0x38));
    }
    else if ((v & MN_OPEN) && (n = mn_around(&sv->g, i, MN_MINE)) > 0)
        sdk_text_num(c, x + 6, y + 2, n, SDK_FONT_LIST,
                     SDK_RGB(num_rgb[n][0], num_rgb[n][1], num_rgb[n][2]));
    if (i == sv->g.at && sv->g.phase <= MN_PLAY)
        for (n = 0; n < 2; n++)
        {
            int s = CELL - 2 * n;

            sdk_fill(c, x + n, y + n, s, 1, C_GOLD);
            sdk_fill(c, x + n, y + n + s - 1, s, 1, C_GOLD);
            sdk_fill(c, x + n, y + n, 1, s, C_GOLD);
            sdk_fill(c, x + n + s - 1, y + n, 1, s, C_GOLD);
        }
}

static void draw_hud(struct sdk_ctx *c)
{
    sdk_fill(c, 0, ay, SDK_LCD_W, BY - ay, C_BACK);
    bd_count(c, BX, ay + 8, MS_LEFT, mn_left(&sv->g));
    bd_count(c, 200, ay + 8, MS_TIME, (int)(sv->g.ms / 1000));
    sdk_dirty(c, ay, BY - ay);
}

static void draw_all(struct sdk_ctx *c)
{
    int i;

    sdk_fill(c, 0, ay, SDK_LCD_W, SDK_LCD_H - ay, C_BACK);
    draw_hud(c);
    for (i = 0; i < MN_W * MN_H; i++)
        draw_cell(c, i);
    sdk_dirty(c, ay, SDK_LCD_H - ay);
    if (sv->g.phase > MN_PLAY)
        bd_over(c, sv->g.phase == MN_WON ? MS_WON : MS_OVER,
                (int)(sv->g.ms / 1000));
}

static void new_game(struct sdk_ctx *c)
{
    static const uint8_t mines[3] = { 15, 21, 28 };
    int l = sdk_setting(c, 0);

    mn_new(&sv->g, mines[l >= 0 && l < 3 ? l : 0]);
    sdk_state_commit(c, sizeof(*sv));
    sdk_log(c, "new mines=%d", sv->g.mines);
}

static int ms_init(struct sdk_ctx *c)
{
    int x, w, h;
    uint16_t len;

    sdk_area(c, &x, &ay, &w, &h);
    sv = sdk_state(c, &len);
    if (!sv)
        return SDK_E_NOMEM;
    last_ms = 0;
    held = false;
    if (len != sizeof(*sv) || sv->ver != 1 || !mn_valid(&sv->g))
    {
        memset(sv, 0, sizeof(*sv));
        sv->ver = 1;
        new_game(c);
    }
    return SDK_OK;
}

static int ms_step(struct sdk_ctx *c, const struct sdk_input *in,
                   uint32_t now_ms)
{
    struct mn_game *g = &sv->g;
    int i, was = g->at, to;

    if (in->menu_pick == BD_NEW)
    {
        new_game(c);
        draw_all(c);
    }
    else if (in->menu_pick == BD_SETTINGS)
        sdk_settings_open(c);
    if (sdk_menu_is_open(c) || (in->flags & SDK_INF_DARK))
    {
        last_ms = 0;
        return SDK_IDLE;
    }
    if (g->phase == MN_PLAY && last_ms)
    {
        uint32_t t = g->ms / 1000;

        g->ms += now_ms - last_ms < 2000 ? now_ms - last_ms : 2000;
        if (g->ms / 1000 != t)
            draw_hud(c);
    }
    last_ms = now_ms;
    if (in->steps && g->phase <= MN_PLAY)
    {
        to = was + in->steps;
        to = to < 0 ? 0 : to >= MN_W * MN_H ? MN_W * MN_H - 1 : to;
        g->at = (uint8_t)to;
        draw_cell(c, was);
        draw_cell(c, to);
        sdk_dirty(c, BY + was / MN_W * CELL, CELL);
        sdk_dirty(c, BY + to / MN_W * CELL, CELL);
    }
    for (i = 0; i < in->n; i++)
    {
        const struct sdk_btn_ev *e = &in->ev[i];
        bool done = false;

        if (e->btn != SDK_BTN_SELECT)
            continue;
        if (e->kind == SDK_IN_PRESS)
            held = false;
        else if (e->kind == SDK_IN_LONG)
        {
            held = true;
            if (mn_flag(g, g->at))      /* one cell and the count */
            {
                sdk_state_commit(c, sizeof(*sv));
                draw_cell(c, g->at);
                sdk_dirty(c, BY + g->at / MN_W * CELL, CELL);
                draw_hud(c);
            }
        }
        else if (e->kind == SDK_IN_RELEASE && !held)
        {
            if (g->phase > MN_PLAY)
            {
                new_game(c);
                done = true;
            }
            else
                done = mn_open(g, g->at, sdk_rand32(c));
            if (done && g->phase > MN_PLAY)
                sdk_log(c, "over won=%d ms=%u", g->phase == MN_WON,
                        (unsigned)g->ms);
        }
        if (done)
        {
            sdk_state_commit(c, sizeof(*sv));
            draw_all(c);
        }
    }
    return g->phase == MN_PLAY ? 500 : SDK_IDLE;
}

static bool ms_back(struct sdk_ctx *c)
{
    if (sdk_menu_is_open(c))
        return false;
    sdk_menu_open(c, &bd_pause);
    return true;
}

static void ms_suspend(struct sdk_ctx *c, enum sdk_why why)
{
    (void)why;
    last_ms = 0;
    sdk_state_commit(c, sizeof(*sv));
}

SDK_DESC_A(mines, 3072, 256, 64, MOD_EXIT_GRACEFUL, 200);
SDK_GAME(mines, ms_strings) = {
    .init = ms_init, .step = ms_step, .back = ms_back,
    .suspend = ms_suspend, .resume = draw_all, .exit = ms_suspend,
    .settings = &ms_settings,
};
