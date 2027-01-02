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
 * iPod UI shell: the button shortcuts
 *
 * Copyright (C) 2026 the ProkBox5g contributors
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

/* What the buttons do beyond the plain press: a card each, with the wheel
 * and the buttons to press lit on it. Settings > Button Shortcuts lists
 * them all; the few that matter most come once by themselves, on the first
 * start (under the legal notice and the battery question), and are never
 * shown again, skipped or not (the hidden setting ipodui_tips_seen). */
#include "config.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "font.h"
#include "lang.h"
#include "settings.h"
#include "ipodui/fe_be.h"
#include "ipodui/anim.h"
#include "ipodui/alarm.h"
#include "ipodui/ipodui.h"
#include "ipodui/menu.h"
#include "ipodui/paint.h"
#include "ipodui/screen_stack.h"
#include "ipodui/theme.h"
#include "ipodui/screens/setwidgets.h"
#include "ipodui/screens/screens.h"

enum { K_SEL = 1, K_MENU = 2, K_PLAY = 4, K_NEXT = 8, K_PREV = 16,
       K_WHEEL = 32,
       K_HOLD = 64,                 /* "Hold" under the wheel */
       K_BOTH = 128,                /* "Together" */
       K_TOUR = 256 };              /* on the first start too */

static const struct tip { short head, body, keys; } tips[] = {
    { LANG_IPODUI_MAIN_MENU, LANG_IPODUI_TIP_HOME, K_MENU | K_HOLD | K_TOUR },
    { LANG_IPODUI_CONTROL, LANG_IPODUI_TIP_CONTROL,
      K_SEL | K_MENU | K_BOTH | K_TOUR },
    { LANG_IPODUI_TIP_MORE_T, LANG_IPODUI_TIP_MORE, K_SEL | K_HOLD | K_TOUR },
    { LANG_IPODUI_NOW_PLAYING, LANG_IPODUI_TIP_NP, K_SEL | K_WHEEL | K_TOUR },
    { LANG_IPODUI_TIP_SEEK_T, LANG_IPODUI_TIP_SEEK,
      K_NEXT | K_PREV | K_HOLD },
    { LANG_IPODUI_TIP_SLEEP_T, LANG_IPODUI_TIP_SLEEP,
      K_PLAY | K_HOLD | K_TOUR },
    { LANG_IPODUI_TIP_FLOW_T, LANG_IPODUI_TIP_FLOW, K_SEL | K_PLAY | K_BOTH },
    { LANG_IPODUI_TIP_TEXT_T, LANG_IPODUI_TIP_TEXT,
      K_NEXT | K_PREV | K_PLAY | K_WHEEL },
    { LANG_IPODUI_VIDEOS, LANG_IPODUI_TIP_VIDEO, K_SEL | K_MENU | K_BOTH },
    { LANG_IPODUI_X_GAMES, LANG_IPODUI_TIP_GAMES, K_SEL | K_PREV | K_HOLD },
    { LANG_IPODUI_USB_MODE, LANG_IPODUI_TIP_USB, K_SEL | K_HOLD },
    { LANG_IPODUI_NEWSW_RESTART, LANG_IPODUI_TIP_RESTART,
      K_SEL | K_MENU | K_HOLD | K_TOUR },
    { LANG_IPODUI_TIP_DISK_T, LANG_IPODUI_TIP_DISK, K_SEL | K_PLAY | K_HOLD },
    { LANG_IPODUI_TIP_APPLE_T, LANG_IPODUI_TIP_APPLE, K_MENU | K_HOLD },
};
#define TIPS        ((int)ARRAYLEN(tips))

/* the tour's last page: where to find them again; not in the list */
static const struct tip tour_end = {
    LANG_IPODUI_TIPS, LANG_IPODUI_TIP_END, K_WHEEL
};

#define ARG_TOUR    100             /* arg: a tip's index + 1, or this */
#define CLICKS      3               /* of the wheel, a page */

#define WHEEL_D     120
#define WHEEL_X     14
#define WHEEL_Y     38
#define WHEEL_CX    (WHEEL_X + WHEEL_D / 2)
#define WHEEL_CY    (WHEEL_Y + WHEEL_D / 2)
#define HUB_R       20
#define KEY_R       19              /* the lit spot under a button */
#define KEY_OFF     40              /* a button's middle from the hub's */
#define TEXT_X      148
#define TEXT_W      (LCD_WIDTH - TEXT_X - 10)
#define HEAD_BASE   52
#define HEAD_PITCH  19
#define BODY_PITCH  16
#define DOTS_Y      220

static struct {
    bool tour;
    int at, clicks;
} t;

static int pages(void)
{
    int i, n = 1;

    if (!t.tour)
        return TIPS;
    for (i = 0; i < TIPS; i++)
        n += (tips[i].keys & K_TOUR) != 0;
    return n;
}

static const struct tip *page(void)
{
    int i, n = t.at;

    if (!t.tour)
        return &tips[t.at];
    for (i = 0; i < TIPS; i++)
        if ((tips[i].keys & K_TOUR) && !n--)
            return &tips[i];
    return &tour_end;
}

/* 16 times the distance of half-pixel offsets dx, dy */
static int dist16(int dx, int dy)
{
    unsigned v = 64u * (unsigned)(dx * dx + dy * dy), r = 0, b;

    for (b = 1u << 11; b; b >>= 1)
        if ((r + b) * (r + b) <= v)
            r += b;
    return (int)r;
}

/* the weight, 0..15, of a disc of radius r at that distance */
static int disc(int r, int d)
{
    return MIN(MAX(r * 16 + 8 - d, 0), 15);
}

static void draw_wheel(int keys)
{
    static const signed char at[5][2] = {       /* K_SEL .. K_PREV */
        { 0, 0 }, { 0, -KEY_OFF }, { 0, KEY_OFF }, { KEY_OFF, 0 },
        { -KEY_OFF, 0 }
    };
    const struct ui_theme *th = ui_theme;
    unsigned bg = th->list_bg, lit = ui_accent(LCD_RGBPACK(0x2c, 0x7c, 0xdc));
    unsigned ring = ui_paint_blend(bg, th->list_fg, 2);
    unsigned rim = ui_paint_blend(bg, th->list_fg, 5);
    fb_data row[WHEEL_D];
    int x, y, k;

    if (keys & K_WHEEL)
        ring = ui_paint_blend(ring, lit, 5);
    for (y = 0; y < WHEEL_D; y++)
    {
        for (x = 0; x < WHEEL_D; x++)
        {
            int dx = 2 * x - (WHEEL_D - 1), dy = 2 * y - (WHEEL_D - 1);
            int d = dist16(dx, dy);
            unsigned c = ui_paint_blend(bg, rim, disc(WHEEL_D / 2 - 1, d));

            c = ui_paint_blend(c, ring, disc(WHEEL_D / 2 - 2, d));
            for (k = 1; k < 5; k++)
                if (keys & (1 << k))
                    c = ui_paint_blend(c, lit,
                                       disc(KEY_R, dist16(dx - 2 * at[k][0],
                                                          dy - 2 * at[k][1])));
            c = ui_paint_blend(c, rim, disc(HUB_R + 1, d));
            c = ui_paint_blend(c, keys & K_SEL ? lit : bg, disc(HUB_R, d));
            row[x] = FB_SCALARPACK(c);
        }
        lcd_bitmap(row, WHEEL_X, WHEEL_Y + y, WHEEL_D, 1);
    }
}

/* a triangle 7 px wide and 11 high, pointing right (dir 1) or left */
static void tri(int x, int cy, int dir)
{
    int i;

    for (i = 0; i < 6; i++)
        lcd_vline(x + dir * i, cy - 5 + i, cy + 5 - i);
}

static void draw_marks(int keys)
{
    const struct ui_theme *th = ui_theme;
    int w, h, cx = WHEEL_CX, cy = WHEEL_CY;

#define INK(k)  lcd_set_foreground(keys & (k) ? th->sel_fg : th->list_fg_dim)
    lcd_set_drawmode(DRMODE_FG);
    lcd_setfont(th->font_small);
    INK(K_MENU);
    lcd_getstringsize("MENU", &w, &h);
    lcd_putsxy(cx - w / 2, cy - KEY_OFF - h / 2, "MENU");
    INK(K_PLAY);
    tri(cx - 8, cy + KEY_OFF, 1);
    lcd_fillrect(cx + 1, cy + KEY_OFF - 5, 2, 11);
    lcd_fillrect(cx + 5, cy + KEY_OFF - 5, 2, 11);
    INK(K_NEXT);
    tri(cx + KEY_OFF - 7, cy, 1);
    tri(cx + KEY_OFF - 1, cy, 1);
    lcd_fillrect(cx + KEY_OFF + 5, cy - 5, 2, 11);
    INK(K_PREV);
    tri(cx - KEY_OFF + 7, cy, -1);
    tri(cx - KEY_OFF + 1, cy, -1);
    lcd_fillrect(cx - KEY_OFF - 6, cy - 5, 2, 11);
#undef INK
}

static void draw_centred(int cx, int y, const char *s)
{
    int w, h;

    lcd_getstringsize(s, &w, &h);
    lcd_putsxy(cx - w / 2, y, s);
}

static int tips_enter(struct ui_screen *s, const void *arg)
{
    int a = (int)(intptr_t)arg;

    t.tour = a == ARG_TOUR;
    t.at = t.tour ? 0 : a - 1;
    t.clicks = 0;
    s->title = str(LANG_IPODUI_TIPS);
    return 0;
}

static void tips_leave(struct ui_screen *s)
{
    (void)s;
    if (!t.tour)
        return;
    global_settings.ipodui_tips_seen = true;    /* skipped counts too */
    fe_settings_save();
    UPDATE_TRACE("tips seen at=%d", t.at);
}

static void tips_draw(struct ui_screen *s, unsigned dirty)
{
    const struct ui_theme *th = ui_theme;
    const struct tip *p = page();
    int i, n = pages(), lines, y;

    (void)s;
    if (!(dirty & UI_DIRTY_BODY))
        return;
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_set_foreground(th->list_bg);
    lcd_fillrect(0, th->header_h, LCD_WIDTH, LCD_HEIGHT - th->header_h);
    draw_wheel(p->keys);
    draw_marks(p->keys);
    lcd_set_foreground(th->list_fg);
    if (p->keys & (K_HOLD | K_BOTH))
        draw_centred(WHEEL_CX, WHEEL_Y + WHEEL_D + 8,
                     str(p->keys & K_HOLD ? LANG_IPODUI_TIP_HOLD
                                          : LANG_IPODUI_TIP_BOTH));
    lcd_setfont(th->font_ui);
    lines = ui_wrap_text(TEXT_X, HEAD_BASE, HEAD_PITCH, TEXT_W, 2,
                         str(p->head));
    y = HEAD_BASE + lines * HEAD_PITCH + 2;
    lcd_setfont(th->font_small);
    lcd_set_foreground(th->list_fg_dim);
    ui_wrap_text(TEXT_X, y, BODY_PITCH, TEXT_W, (200 - y) / BODY_PITCH + 1,
                 str(p->body));
    if (t.tour)
        draw_centred(LCD_WIDTH / 2, DOTS_Y - 20,
                     str(t.at == n - 1 ? LANG_IPODUI_TIP_DONE
                                       : LANG_IPODUI_TIP_NEXT));
    for (i = 0; i < n; i++)
    {
        lcd_set_foreground(i == t.at ? th->list_fg : ui_paint_blend(
                               th->list_bg, th->list_fg, 4));
        lcd_fillrect(LCD_WIDTH / 2 - n * 5 + i * 10 + 3, DOTS_Y, 5, 5);
    }
    lcd_set_drawmode(DRMODE_SOLID);
    UPDATE_TRACE("tips page=%d/%d tour=%d lines=%d", t.at + 1, n, t.tour,
                 lines);
}

static void go(int to)
{
    to = MIN(MAX(to, 0), pages() - 1);
    if (to == t.at)
        return;
    t.at = to;
    ui_invalidate(UI_DIRTY_BODY);
}

static enum ui_result tips_input(struct ui_screen *s,
                                 const struct ui_input *in)
{
    int turn;

    (void)s;
    switch (in->key)
    {
    case UI_KEY_WHEEL:
        t.clicks += in->wheel_steps > 0 ? 1 : -1;
        turn = t.clicks / CLICKS;
        t.clicks -= turn * CLICKS;
        if (turn)
            go(t.at + turn);
        return UI_HANDLED;
    case UI_KEY_SELECT:
        if (!in->release || in->long_press)
            return UI_HANDLED;
        if (!t.tour || t.at == pages() - 1)
            return UI_POP;
        go(t.at + 1);
        return UI_HANDLED;
    case UI_KEY_MENU:
        return in->release && !in->long_press ? UI_POP : UI_HANDLED;
    default:
        return UI_IGNORED;          /* the music's keys */
    }
}

static const struct ui_screen_ops tips_screen = {
    .name    = "tips",
    .enter   = tips_enter,
    .leave   = tips_leave,
    .draw    = tips_draw,
    .input   = tips_input,
};

static struct ui_menu_item rows[TIPS];
static struct ui_menu list = { NULL, rows, TIPS, false, false, NULL };

void ui_tips_list(void)
{
    int i;

    for (i = 0; i < TIPS; i++)
    {
        rows[i].label = str(tips[i].head);
        rows[i].target = &tips_screen;
        rows[i].arg = (const void *)(intptr_t)(i + 1);  /* NULL: label */
    }
    list.title = str(LANG_IPODUI_TIPS);
    ui_push(&ui_menu_screen, &list);
}

#ifdef SIMULATOR
extern const char *sim_script_file;     /* sim_script.c */
#endif

void ui_tips_boot(void)
{
    if (global_settings.ipodui_tips_seen || alarm_ringing())
        return;
#ifdef SIMULATOR
    if (sim_script_file && !getenv("IPODUI_SIM_TIPS"))
        return;
#endif
    if (ui_push_t(&tips_screen, (void *)(intptr_t)ARG_TOUR, UI_T_SYSTEM) < 0)
        return;
    (void)ui_take_transition();         /* up at once, no slide */
    ui_invalidate(UI_DIRTY_ALL);
    UPDATE_TRACE("tips shown%s", "");
}
