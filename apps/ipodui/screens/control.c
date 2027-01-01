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
 * or presses a tile. The idea is RockWheel's.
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
#include "ipodui/ipodui.h"
#include "ipodui/theme.h"
#include "ipodui/paint.h"
#include "ipodui/header.h"
#include "ipodui/anim.h"
#include "ipodui/usbscreen.h"
#include "ipodui/sysscreen.h"
#include "ipodui/np_playback.h"
#include "ipodui/screens/screens.h"

enum { C_VOLUME, C_BRIGHT, C_TILES, C_ITEMS = C_TILES + 6 };

#define HELD        0x100       /* s->priv: the wheel moves the slider */
#define MARGIN      10
#define SLIDER_H    46
#define SLIDER_Y(i) (28 + (i) * (SLIDER_H + 5))
#define TILE_W      96
#define TILE_H      47
#define TILE_X(i)   (MARGIN + (i) % 3 * (TILE_W + 6))
#define TILE_Y(i)   (130 + (i) / 3 * (TILE_H + 5))
#define BAR_X       (MARGIN + 36)
#define BAR_W       (LCD_WIDTH - 2 * BAR_X)
#define BAR_H       6

static const unsigned char tile_row[] = {
    UI_QUICK_SHUFFLE, UI_QUICK_REPEAT, UI_QUICK_NIGHT, UI_QUICK_THEME,
    UI_QUICK_EQ,                /* and the last: More */
};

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

static void draw_tile(int i, bool on)
{
    int x, y, w, h;
    const char *name, *value = NULL;

    item_rect(i, &x, &y, &w, &h);
    box(x, y, w, h, on);
    if (i - C_TILES < (int)ARRAYLEN(tile_row))
        name = ui_quick_row(tile_row[i - C_TILES], &value);
    else
        name = str(LANG_IPODUI_MORE);
    lcd_set_foreground(LCD_WHITE);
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
    (void)arg;
    s->priv = (void *)(intptr_t)C_VOLUME;
    s->title = str(LANG_IPODUI_CONTROL);
    s->header_w = UI_HEADER_DARK;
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
        ui_dark_body(by[k], bh[k]);
    memset(&vp, 0, sizeof(vp));
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT;
    vp.flags = VP_DEFAULT_FLAGS;
    vp.drawmode = DRMODE_FG;
    for (i = 0; i < C_ITEMS; i++)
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
            draw_tile(i, i == chosen(s));
    }
    lcd_set_viewport(NULL);
}

static void again(int i)
{
    int x, y, w, h;

    item_rect(i, &x, &y, &w, &h);
    ui_invalidate_band(y, h);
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
            else
                ui_brightness_step(in->wheel_steps);
            again(now);
            return UI_HANDLED;
        }
        to = MIN(MAX(now + in->wheel_steps, 0), C_ITEMS - 1);
        if (to != now)
        {
            s->priv = (void *)(intptr_t)to;
            again(now);
            again(to);
        }
        return UI_HANDLED;

    case UI_KEY_SELECT:
        if (!in->release || in->long_press)
            return UI_HANDLED;
        UPDATE_TRACE("control %d%s", now, held(s) ? " done" : "");
        if (now < C_TILES)
        {
            s->priv = (void *)(intptr_t)(held(s) ? now : now | HELD);
            again(now);
        }
        else if (now - C_TILES < (int)ARRAYLEN(tile_row))
        {
            ui_quick_act(tile_row[now - C_TILES]);
            ui_invalidate(UI_DIRTY_BODY | UI_DIRTY_HEADER);
        }
        else
            ui_quick_list();
        return UI_HANDLED;

    case UI_KEY_MENU:
        if (!held(s))
            return UI_IGNORED;
        if (in->release && !in->long_press)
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
