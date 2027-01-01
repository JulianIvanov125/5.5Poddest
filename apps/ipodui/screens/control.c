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
 * iPod UI shell: the Control Center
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
/* SELECT and MENU together: the volume and the brightness on sliders, and
 * six tiles: Shuffle, Repeat, Night Mode, Theme, EQ and the whole Quick
 * Menu. The wheel goes from one to the next; the centre button takes hold
 * of a slider (the wheel then moves it, until the centre button or MENU)
 * or presses a tile. A tile held changes: the wheel goes through the Quick
 * Menu's rows no other tile shows, until the centre button or MENU.
 * Past the last tile is a second page: the settings the user put there, from
 * Settings (a row held, ui_quick_add()) or with its last tile, a plus; held,
 * a tile leaves it. The idea is RockWheel's.
 *
 * s->priv holds the choice: nothing allocates. */
#include "config.h"
#include <stdio.h>
#include <string.h>
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "font.h"
#include "lang.h"
#include "settings.h"
#include "ipodui/fe_be.h"
#include "ipodui/ipodui.h"
#include "ipodui/theme.h"
#include "ipodui/paint.h"
#include "ipodui/header.h"
#include "ipodui/anim.h"
#include "ipodui/usbscreen.h"
#include "ipodui/sysscreen.h"
#include "ipodui/np_playback.h"
#include "ipodui/screens/screens.h"

enum { C_VOLUME, C_BRIGHT, C_TILES, C_MORE = C_TILES + UI_QUICK_TILES, C_ITEMS,
       C_PAGE2 = C_ITEMS };     /* ... and on: the second page's */

#define HELD        0x100       /* s->priv: the wheel moves the slider, or
                                 * changes the tile */
#define FULL        0x200       /* ... no room for the row that was held */
#define PLUS_SHIFT  16          /* ... the row the plus shows while held */
#define MARGIN      10
#define SLIDER_H    46
#define SLIDER_Y(i) (28 + (i) * (SLIDER_H + 5))
#define TILE_W      96
#define TILE_H      47
#define TILE_X(i)   (MARGIN + (i) % 3 * (TILE_W + 6))
#define TILE_Y(i)   (130 + (i) / 3 * (TILE_H + 5))
#define TILE2_H     60
#define TILE2_Y(i)  (28 + (i) / 3 * (TILE2_H + 5))
#define DOTS_Y      233         /* which page */
#define BAR_X       (MARGIN + 36)
#define BAR_W       (LCD_WIDTH - 2 * BAR_X)
#define BAR_H       6

_Static_assert(UI_QUICK_TILES_DEFAULT == 0x54321,
               "settings_list.c: ipodui control tiles");

/* The Quick Menu's row tile t shows. The brightness has its slider. */
static int tile_row(int t)
{
    int row = global_settings.ipodui_tiles >> (4 * t) & 0xf;

    return row > UI_QUICK_BRIGHTNESS && row < ui_quick_rows() ? row
           : UI_QUICK_TILES_DEFAULT >> (4 * t) & 0xf;
}

/* The next row after tile t's, that way, that no other tile shows */
static void tile_step(int t, int steps)
{
    int dir = steps < 0 ? -1 : 1, rows = ui_quick_rows(), row = tile_row(t);
    int i;

    for (steps *= dir; steps > 0; steps--)
        do
        {
            row += dir;
            if (row >= rows)
                row = UI_QUICK_BRIGHTNESS + 1;
            else if (row <= UI_QUICK_BRIGHTNESS)
                row = rows - 1;
            for (i = 0; i < UI_QUICK_TILES; i++)
                if (i != t && tile_row(i) == row)
                    break;
        } while (i < UI_QUICK_TILES);
    global_settings.ipodui_tiles =
        (global_settings.ipodui_tiles & ~(0xf << (4 * t))) | row << (4 * t);
}

/* -- the second page: global_settings.ipodui_tiles2 -- */

static int page2_count(void)
{
    int i, n = 0;

    for (i = 0; i < ui_quick_all(); i++)
        n += global_settings.ipodui_tiles2 >> i & 1;
    return MIN(n, UI_QUICK_PAGE2);
}

/* The row of its tile t, or -1: the plus */
static int page2_row(int t)
{
    int i;

    for (i = 0; i < ui_quick_all(); i++)
        if (global_settings.ipodui_tiles2 >> i & 1 && t-- == 0)
            return i;
    return -1;
}

/* Where row's tile is, on either page; -1: nowhere */
static int row_item(int row)
{
    int t;

    if (row == UI_QUICK_BRIGHTNESS)
        return C_BRIGHT;
    for (t = 0; t < UI_QUICK_TILES; t++)
        if (tile_row(t) == row)
            return C_TILES + t;
    for (t = 0; t < page2_count(); t++)
        if (page2_row(t) == row)
            return C_PAGE2 + t;
    return -1;
}

/* The next row after 'row', that way, without a tile; -1: all have one */
static int free_row(int row, int dir)
{
    int n = ui_quick_all(), i;

    for (i = 0; i < n; i++)
    {
        row = (row + dir + n) % n;
        if (row_item(row) < 0)
            return row;
    }
    return -1;
}

/* How many things the wheel goes through: with the plus, if there is room */
static int items(void)
{
    int n = page2_count();

    return C_PAGE2 + n + (n < UI_QUICK_PAGE2 && free_row(0, 1) >= 0);
}

static void page2_set(int row, bool on)
{
    global_settings.ipodui_tiles2 =
        (global_settings.ipodui_tiles2 & ~(1 << row)) | on << row;
    fe_settings_save();
    UPDATE_TRACE("control page2 row=%d on=%d", row, on);
}

/* The header says what the centre button or the wheel does to a tile */
static void title(struct ui_screen *s)
{
    int now = (int)(intptr_t)s->priv, i = now & 0xff;
    bool plain = i < C_TILES || i == C_MORE
                 || (i >= C_PAGE2 && page2_row(i - C_PAGE2) < 0);
    const char *t = str(now & FULL ? LANG_IPODUI_TILE_FULL
                        : now & HELD && i >= C_TILES ? LANG_IPODUI_TILE_WHEEL
                        : plain ? LANG_IPODUI_CONTROL
                        : i >= C_PAGE2 ? LANG_IPODUI_TILE_REMOVE
                        : LANG_IPODUI_TILE_HOLD);

    if (t != s->title)
    {
        s->title = t;
        ui_invalidate(UI_DIRTY_HEADER);
    }
}

static int chosen(const struct ui_screen *s)
{
    return (int)(intptr_t)s->priv & 0xff;
}

static bool held(const struct ui_screen *s)
{
    return ((int)(intptr_t)s->priv & HELD) != 0;
}

static void item_rect(int i, int *x, int *y, int *w, int *h)
{
    bool tile = i >= C_TILES;

    if (i >= C_PAGE2)
    {
        *x = TILE_X(i - C_PAGE2);
        *y = TILE2_Y(i - C_PAGE2);
        *w = TILE_W;
        *h = TILE2_H;
        return;
    }
    *x = tile ? TILE_X(i - C_TILES) : MARGIN;
    *y = tile ? TILE_Y(i - C_TILES) : SLIDER_Y(i);
    *w = tile ? TILE_W : LCD_WIDTH - 2 * MARGIN;
    *h = tile ? TILE_H : SLIDER_H;
}

static void box(int x, int y, int w, int h, bool on)
{
    int j;

    for (j = 0; j < h; j++)
    {
        int in = j == 0 || j == h - 1 ? 2 : j == 1 || j == h - 2;

        lcd_set_foreground(on ? ui_paint_selection_row(j, h)
            : j == 0 ? LCD_RGBPACK(0x58, 0x5e, 0x66)
            : ui_paint_blend(LCD_RGBPACK(0x30, 0x34, 0x3a),
                             LCD_RGBPACK(0x08, 0x09, 0x0b), j * 15 / h));
        lcd_hline(x + in, x + w - 1 - in, y + j);
    }
}

static void bar(int y, int pct, bool grip)
{
    int j, fill = pct * BAR_W / 100;

    for (j = 0; j < BAR_H; j++)
    {
        int in = j == 0 || j == BAR_H - 1;

        lcd_set_foreground(LCD_RGBPACK(0x58, 0x5c, 0x64));
        lcd_hline(BAR_X + in, BAR_X + BAR_W - 1 - in, y + j);
        lcd_set_foreground(LCD_RGBPACK(0xf0, 0xf2, 0xf6));
        if (fill > 2 * in)
            lcd_hline(BAR_X + in, BAR_X + fill - 1 - in, y + j);
    }
    if (grip)                   /* the wheel has it: a knob */
        for (j = -4; j < BAR_H + 4; j++)
        {
            int in = j == -4 || j == BAR_H + 3 ? 3
                     : j == -3 || j == BAR_H + 2 ? 1 : 0;

            lcd_hline(BAR_X + fill - 6 + in, BAR_X + fill + 6 - in, y + j);
        }
}

/* A loudspeaker, with 'waves' arcs (original drawing) */
static void speaker(int x, int yc, int waves)
{
    static const signed char arc[][2] = { { 0, 4 }, { 1, 3 }, { 2, 1 } };
    int i, k, w;

    for (i = 0; i < 9; i++)
    {
        int half = i < 4 ? 2 : i - 1;

        lcd_vline(x + i, yc - half, yc + half);
    }
    for (w = 0; w < waves; w++)
        for (k = 0; k < 3; k++)
            for (i = -1; i <= 1; i += 2)
            {
                int ax = x + 11 + w * 4 + arc[k][0];

                lcd_vline(ax, yc + i * arc[k][1], yc + i * arc[k][1]);
                lcd_vline(ax, yc + i * (arc[k][1] + w), yc + i * arc[k][1]);
            }
}

static void text(int x, int base, int w, int align, const char *s, int font)
{
    int tw, asc = font_get(font)->ascent;

    lcd_getstringsize((const unsigned char *)s, &tw, NULL);
    if (align == 0)
        ui_paint_text_centre(x + w / 2, base, w, s);
    else
        lcd_putsxy(align < 0 ? x : x + w - tw, base - asc,
                   (const unsigned char *)s);
}

static void draw_slider(int i, bool on, bool grip)
{
    int x, y, w, h, yc;
    int pct = i == C_VOLUME ? np_pb_volume_pct() : ui_brightness_pct();
    char num[16];

    item_rect(i, &x, &y, &w, &h);
    box(x, y, w, h, on);
    lcd_set_foreground(LCD_WHITE);
    text(x + 10, y + 17, w - 20, -1, str(i == C_VOLUME ? LANG_IPODUI_VOLUME
                                         : LANG_IPODUI_BRIGHTNESS),
         ui_theme->font_ui);
    snprintf(num, sizeof(num), str(LANG_IPODUI_PERCENT), pct);
    text(x + 10, y + 17, w - 20, 1, num, ui_theme->font_ui);
    yc = y + 31;
    if (i == C_VOLUME)
    {
        speaker(x + 14, yc, 0);
        speaker(x + w - 30, yc, 2);
    }
    else
    {
        ui_sys_glyph(UI_SYS_MOON, x + 12,
                     yc - ui_sys_glyph_h(UI_SYS_MOON) / 2, LCD_WHITE);
        ui_sys_glyph(UI_SYS_SUN, x + w - 12 - ui_sys_glyph_w(UI_SYS_SUN),
                     yc - ui_sys_glyph_h(UI_SYS_SUN) / 2, LCD_WHITE);
    }
    bar(yc - BAR_H / 2, pct, grip);
}

/* An arrow at each side: the wheel changes the tile */
static void arrows(int x, int y, int w, int h)
{
    int j;

    for (j = 0; j < 5; j++)
    {
        lcd_vline(x + 4 + j, y + h / 2 - j, y + h / 2 + j);
        lcd_vline(x + w - 5 - j, y + h / 2 - j, y + h / 2 + j);
    }
}

static void draw_tile(int i, bool on, bool change, int plus)
{
    int x, y, w, h, row = i < C_MORE ? tile_row(i - C_TILES)
                          : i < C_PAGE2 ? -1 : page2_row(i - C_PAGE2);
    const char *name, *value = NULL;

    item_rect(i, &x, &y, &w, &h);
    box(x, y, w, h, on);
    lcd_set_foreground(LCD_WHITE);
    if (i >= C_PAGE2 && row < 0)
    {
        if (!change)
        {
            lcd_fillrect(x + w / 2 - 10, y + h / 2 - 1, 21, 3);
            lcd_fillrect(x + w / 2 - 1, y + h / 2 - 10, 3, 21);
            return;
        }
        row = plus;
    }
    name = row < 0 ? (const char *)str(LANG_IPODUI_MORE)
                   : ui_quick_row(row, &value);
    if (change)
    {
        arrows(x, y, w, h);
        x += 8;
        w -= 16;
    }
    y += (h - TILE_H) / 2;
    text(x + 4, y + (value ? 20 : 28), w - 8, 0, name, 0);
    if (value)
    {
        if (!on)
            lcd_set_foreground(LCD_RGBPACK(0xb4, 0xba, 0xc4));
        text(x + 4, y + 37, w - 8, 0, value, 0);
    }
}

static int ctl_enter(struct ui_screen *s, const void *arg)
{
    int row = (int)(intptr_t)arg - 1, at = C_VOLUME;

    if (row >= 0)
    {
        at = row_item(row);
        if (at < 0 && page2_count() < UI_QUICK_PAGE2)
        {
            page2_set(row, true);
            at = row_item(row);
        }
        if (at < 0)
            at = C_PAGE2 | FULL;
    }
    s->priv = (void *)(intptr_t)at;
    s->header_w = UI_HEADER_DARK;
    title(s);
    return 0;
}

static void ctl_leave(struct ui_screen *s)
{
    (void)s;
    ui_brightness_save();
}

static void ctl_draw(struct ui_screen *s, unsigned dirty)
{
    struct viewport vp;
    int by[UI_BANDS_MAX], bh[UI_BANDS_MAX], i, k, n = 1;
    bool two = chosen(s) >= C_PAGE2;

    if (dirty & UI_DIRTY_BODY)
    {
        by[0] = UI_DARK_HDR_H;
        bh[0] = LCD_HEIGHT - UI_DARK_HDR_H;
    }
    else if (dirty & UI_DIRTY_BAND)
        n = ui_dirty_bands(by, bh);
    else
        return;
    for (k = 0; k < n; k++)
    {
        if (by[k] < UI_DARK_HDR_H)
        {
            bh[k] -= UI_DARK_HDR_H - by[k];
            by[k] = UI_DARK_HDR_H;
        }
        ui_dark_body(by[k], bh[k]);
    }
    memset(&vp, 0, sizeof(vp));
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT;
    vp.flags = VP_DEFAULT_FLAGS;
    vp.drawmode = DRMODE_FG;
    lcd_set_viewport(&vp);
    for (i = 0; i < 2; i++)
    {
        lcd_set_foreground(i == two ? LCD_WHITE
                           : LCD_RGBPACK(0x68, 0x6e, 0x78));
        lcd_fillrect(LCD_WIDTH / 2 - 7 + i * 10, DOTS_Y, 4, 4);
    }
    for (i = two ? C_PAGE2 : 0; i < (two ? items() : C_ITEMS); i++)
    {
        int x, y, w, h;

        item_rect(i, &x, &y, &w, &h);
        for (k = 0; k < n; k++)
            if (y < by[k] + bh[k] && y + h > by[k])
                break;
        if (k == n)
            continue;
        vp.font = i < C_TILES ? ui_theme->font_ui : ui_theme->font_small;
        lcd_set_viewport(&vp);
        if (i < C_TILES)
            draw_slider(i, i == chosen(s), i == chosen(s) && held(s));
        else
            draw_tile(i, i == chosen(s), i == chosen(s) && held(s),
                      (int)(intptr_t)s->priv >> PLUS_SHIFT);
    }
    lcd_set_viewport(NULL);
}

static void again(int i)
{
    int x, y, w, h;

    item_rect(i, &x, &y, &w, &h);
    ui_invalidate_band(y, h);
}

/* All below a header, as a list's (the dark one's last rows stay) */
static void page_again(void)
{
    ui_invalidate_band(ui_theme->header_h, LCD_HEIGHT - ui_theme->header_h);
}

static void choose(struct ui_screen *s, int i)
{
    s->priv = (void *)(intptr_t)i;
    page_again();
    title(s);
}

static void tile_done(struct ui_screen *s)
{
    int now = chosen(s);

    if (now >= C_PAGE2)                 /* the plus: the row it shows */
    {
        int row = (int)(intptr_t)s->priv >> PLUS_SHIFT;

        page2_set(row, true);
        choose(s, row_item(row));
        return;
    }
    s->priv = (void *)(intptr_t)now;
    fe_settings_save();
    again(now);
    title(s);
    UPDATE_TRACE("control tile %d row=%d", now - C_TILES,
                 tile_row(now - C_TILES));
}

static enum ui_result ctl_input(struct ui_screen *s, const struct ui_input *in)
{
    int now = chosen(s), to;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        if (held(s))
        {
            if (now == C_VOLUME)
                np_pb_volume_step(in->wheel_steps);
            else if (now >= C_PAGE2)
            {
                int row = (int)(intptr_t)s->priv >> PLUS_SHIFT, k;

                for (k = in->wheel_steps; k; k -= k < 0 ? -1 : 1)
                    row = free_row(row, k < 0 ? -1 : 1);
                s->priv = (void *)(intptr_t)(row << PLUS_SHIFT | HELD | now);
            }
            else if (now >= C_TILES)
                tile_step(now - C_TILES, in->wheel_steps);
            else
                ui_brightness_step(in->wheel_steps);
            again(now);
            return UI_HANDLED;
        }
        to = MIN(MAX(now + in->wheel_steps, 0), items() - 1);
        if ((to >= C_PAGE2) != (now >= C_PAGE2))
            choose(s, to);
        else if (to != now)
        {
            s->priv = (void *)(intptr_t)to;
            again(now);
            again(to);
            title(s);
        }
        return UI_HANDLED;

    case UI_KEY_SELECT:
        if (in->long_press && !in->release && now >= C_TILES
            && now < C_MORE && !held(s))
        {
            s->priv = (void *)(intptr_t)(now | HELD);
            again(now);
            title(s);
        }
        else if (in->long_press && !in->release && now >= C_PAGE2
                 && page2_row(now - C_PAGE2) >= 0)
        {
            page2_set(page2_row(now - C_PAGE2), false);
            choose(s, MIN(now, items() - 1));
        }
        if (!in->release || in->long_press)
            return UI_HANDLED;
        if (held(s) && now >= C_TILES)
        {
            tile_done(s);
            return UI_HANDLED;
        }
        UPDATE_TRACE("control %d%s", now, held(s) ? " done" : "");
        if (now < C_TILES)
        {
            s->priv = (void *)(intptr_t)(held(s) ? now : now | HELD);
            again(now);
        }
        else if (now < C_MORE)
        {
            ui_quick_act(tile_row(now - C_TILES));
            ui_invalidate(UI_DIRTY_BODY | UI_DIRTY_HEADER);
        }
        else if (now == C_MORE)
            ui_quick_list();
        else if (page2_row(now - C_PAGE2) >= 0)
        {
            ui_quick_act(page2_row(now - C_PAGE2));
            ui_invalidate(UI_DIRTY_BODY | UI_DIRTY_HEADER);
        }
        else
            choose(s, free_row(0, 1) << PLUS_SHIFT | HELD | now);
        return UI_HANDLED;

    case UI_KEY_MENU:
        if (!held(s))
            return UI_IGNORED;
        if (in->release && !in->long_press && now >= C_PAGE2)
            choose(s, now);             /* the plus again: nothing added */
        else if (in->release && !in->long_press && now >= C_TILES)
            tile_done(s);
        else if (in->release && !in->long_press)
        {
            s->priv = (void *)(intptr_t)now;
            again(now);
        }
        return UI_HANDLED;

    default:
        return UI_IGNORED;
    }
}

const struct ui_screen_ops ui_control_screen = {
    .name    = "control",
    .enter   = ctl_enter,
    .leave   = ctl_leave,
    .draw    = ctl_draw,
    .input   = ctl_input,
    .timeout = NULL,
};
