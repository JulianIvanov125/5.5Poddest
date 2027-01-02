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
/* Snake on the SDK (Class A). Turning the wheel turns the snake, right with
 * the clock and left against it. MENU: the pause menu. Two or three cells
 * are drawn a move, nothing in between. */
#include "ipodui/games/board.h"
#include "lang.h"
#include "snake_core.h"

enum { SS_NAME, SS_SCORE, SS_BEST, SS_OVER, SS_SPEED, SS_SLOW, SS_NORMAL,
       SS_FAST, SS__N };
static const uint16_t ss_lang[SS__N] = {
    LANG_IPODUI_X_SNAKE, LANG_IPODUI_X_G_SCORE, LANG_IPODUI_X_G_BEST,
    LANG_IPODUI_X_G_GAME_OVER, LANG_IPODUI_X_G_SPEED, LANG_IPODUI_X_G_SLOW,
    LANG_IPODUI_X_G_NORMAL, LANG_IPODUI_X_G_FAST };
static const struct sdk_strings ss_strings = { SS__N, ss_lang };
static const uint16_t ss_speeds[3] = { SS_SLOW, SS_NORMAL, SS_FAST };
static const struct sdk_setting ss_set[] = {
    { .label = SS_SPEED, .kind = SDK_SET_CHOICE, .n = 3, .def = 1,
      .apply = SDK_APPLY_NOW, .values = ss_speeds } };
static const struct sdk_settings ss_settings = { .version = 1, .n = 1,
                                                 .s = ss_set };

#define CELL    16
#define BX      8
#define BY      44
#define CLICKS  3                       /* of the wheel, a turn */
#define TURN_GAP_MS 250                 /* a rest starts the count anew */
#define C_FIELD SDK_RGB(0x18, 0x30, 0x24)
#define C_SNAKE SDK_RGB(0x58, 0xc8, 0x60)
#define C_HEAD  SDK_RGB(0xa0, 0xf0, 0x80)
#define C_FOOD  SDK_RGB(0xf0, 0x50, 0x40)

struct ss_save { uint8_t ver, pad[3]; uint32_t best; struct sn_game g; };

static struct ss_save *sv;
static int ay, clicks;
static uint32_t next_ms, wheel_ms;
static bool pause_next;

static int score(void)
{
    return sv->g.len - 4;
}

static void cell(struct sdk_ctx *c, int i, sdk_px col)
{
    int x = BX + i % SN_W * CELL, y = BY + i / SN_W * CELL;

    if (col == C_FIELD)
        sdk_fill(c, x, y, CELL, CELL, col);
    else
        bd_tile(c, x + 1, y + 1, CELL - 2, CELL - 2, col);
    sdk_dirty(c, y, CELL);
}

static void draw_hud(struct sdk_ctx *c)
{
    sdk_fill(c, 0, ay, SDK_LCD_W, BY - 2 - ay, C_BACK);
    bd_count(c, BX, ay + 5, SS_SCORE, score());
    bd_count(c, 200, ay + 5, SS_BEST, (int)sv->best);
    sdk_dirty(c, ay, BY - 2 - ay);
}

static void draw_all(struct sdk_ctx *c)
{
    int i;

    sdk_fill(c, 0, ay, SDK_LCD_W, SDK_LCD_H - ay, C_BACK);
    draw_hud(c);
    sdk_fill(c, BX - 2, BY - 2, SN_W * CELL + 4, SN_H * CELL + 4, C_PANLN);
    sdk_fill(c, BX, BY, SN_W * CELL, SN_H * CELL, C_FIELD);
    cell(c, sv->g.food, C_FOOD);
    for (i = sv->g.len - 1; i >= 0; i--)
        cell(c, sn_cell(&sv->g, i), i ? C_SNAKE : C_HEAD);
    sdk_dirty(c, ay, SDK_LCD_H - ay);
    if (sv->g.over)
        bd_over(c, SS_OVER, score());
}

static void new_game(struct sdk_ctx *c)
{
    sn_new(&sv->g, sdk_rand32(c));
    next_ms = 0;
    clicks = 0;
    sdk_state_commit(c, sizeof(*sv));
    sdk_log(c, "new%s", "");
}

static int ss_init(struct sdk_ctx *c)
{
    int x, w, h;
    uint16_t len;

    sdk_area(c, &x, &ay, &w, &h);
    sv = sdk_state(c, &len);
    if (!sv)
        return SDK_E_NOMEM;
    sdk_wheel_mode(c, SDK_WHEEL_REL_RAW);
    next_ms = wheel_ms = 0;
    clicks = 0;
    pause_next = true;
    if (len != sizeof(*sv) || sv->ver != 1 || !sn_valid(&sv->g))
    {
        memset(sv, 0, sizeof(*sv));
        sv->ver = 1;
        new_game(c);
        pause_next = false;
    }
    return SDK_OK;
}

static int ss_step(struct sdk_ctx *c, const struct sdk_input *in,
                   uint32_t now_ms)
{
    static const uint8_t ms10[3] = { 24, 16, 10 };
    struct sn_game *g = &sv->g;
    int i, r, tail, head, sp = sdk_setting(c, 0);
    uint32_t gap = 10u * ms10[sp >= 0 && sp < 3 ? sp : 1];

    if (in->menu_pick == BD_NEW)
    {
        new_game(c);
        draw_all(c);
    }
    else if (in->menu_pick == BD_SETTINGS)
        sdk_settings_open(c);
    if (pause_next && !g->over)
        sdk_menu_open(c, &bd_pause);
    pause_next = false;
    if (sdk_menu_is_open(c))
    {
        next_ms = 0;
        return SDK_IDLE;
    }
    for (i = 0; i < in->n; i++)
        if (g->over && in->ev[i].btn == SDK_BTN_SELECT
            && in->ev[i].kind == SDK_IN_PRESS)
        {
            new_game(c);
            draw_all(c);
        }
    if (g->over)
        return SDK_IDLE;
    if (in->steps)
    {
        if (now_ms - wheel_ms > TURN_GAP_MS
            || (clicks > 0) != (in->steps > 0))
            clicks = 0;
        wheel_ms = now_ms;
        clicks += in->steps;
        while (clicks >= CLICKS || clicks <= -CLICKS)
        {
            sn_turn(g, clicks);
            clicks -= clicks > 0 ? CLICKS : -CLICKS;
        }
    }
    if (!next_ms)
        next_ms = now_ms + gap;
    if ((int32_t)(now_ms - next_ms) < 0)
        return (int)(next_ms - now_ms) > SDK_FRAME_MIN_MS
               ? (int)(next_ms - now_ms) : SDK_FRAME_MIN_MS;
    next_ms = now_ms + gap;
    tail = sn_cell(g, g->len - 1);
    head = sn_cell(g, 0);
    r = sn_step(g, sdk_rand32(c));
    if (r != SN_DIED)
    {
        if (r == SN_MOVED)
            cell(c, tail, C_FIELD);
        cell(c, head, C_SNAKE);
        cell(c, sn_cell(g, 0), C_HEAD);
    }
    if (r == SN_ATE)
    {
        sdk_click(c);
        cell(c, g->food, C_FOOD);
        if ((uint32_t)score() > sv->best)
            sv->best = (uint32_t)score();
        draw_hud(c);
    }
    if (g->over)
    {
        sdk_log(c, "over score=%d", score());
        sdk_state_commit(c, sizeof(*sv));
        bd_over(c, SS_OVER, score());
        return SDK_IDLE;
    }
    return (int)gap;
}

static bool ss_back(struct sdk_ctx *c)
{
    if (sdk_menu_is_open(c))
        return false;
    sdk_menu_open(c, &bd_pause);
    return true;
}

static void ss_suspend(struct sdk_ctx *c, enum sdk_why why)
{
    (void)why;
    pause_next = true;
    sdk_state_commit(c, sizeof(*sv));
}

SDK_DESC_A(snake, 3072, 256, 64, MOD_EXIT_GRACEFUL, 200);
SDK_GAME(snake, ss_strings) = {
    .init = ss_init, .step = ss_step, .back = ss_back,
    .suspend = ss_suspend, .resume = draw_all, .exit = ss_suspend,
    .settings = &ss_settings,
};
