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
/* The 10 Bands EQ: ten sliders, 32 Hz to 16 kHz. Opened by its row in
 * Settings > EQ, which makes it the EQ in use. The wheel picks a band; the
 * centre button takes it, the wheel then sets its level, its frequency and
 * its width (the centre button goes on to the next), and Menu lets it go.
 * Hold the centre button: all flat, an octave each. Play compares
 * with all flat. Next asks for a name and keeps it as a file of /EQ. A change is played as soon as the sound buffered before it
 * has passed; it is saved when the screen is left. */
#include "config.h"
#include <stdio.h>
#include <string.h>
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "lang.h"
#include "settings.h"
#include "ipodui/fe_be.h"
#include "ipodui/theme.h"
#include "ipodui/anim.h"
#include "ipodui/paint.h"
#include "ipodui/screen_stack.h"
#include "ipodui/uilog.h"
#include "ipodui/eqlab_core.h"
#include "ipodui/eqfile_core.h"
#include "ipodui/eq_custom.h"
#include "ipodui/screens/screens.h"

#define BANDS       EQ_NUM_BANDS
#define COL_W       (LCD_WIDTH / BANDS)
#define READ_Y      34              /* text baselines */
#define VALUE_Y     50
#define Y_TOP       66              /* +EQTEN_MAX */
#define DB_PX       5
#define Y_ZERO      (Y_TOP + EQTEN_MAX * DB_PX)
#define Y_BOT       (Y_ZERO + EQTEN_MAX * DB_PX)
#define FREQ_Y      (Y_BOT + 20)
#define HINT_Y      (LCD_HEIGHT - 8)
#define PLOT_Y      (Y_TOP - 6)     /* its rows, the band's blue too */
#define PLOT_H      (FREQ_Y + 6 - PLOT_Y)
#define FRAME_TICKS (HZ / 30 + 1)

#define COL_BG      ui_theme->list_bg
#define COL_SEL     UI_DK(LCD_RGBPACK(0xdc, 0xe7, 0xfa), \
                        LCD_RGBPACK(0x1e, 0x2c, 0x46))
#define COL_GRID    UI_DK(LCD_RGBPACK(0xe2, 0xe2, 0xe2), \
                        LCD_RGBPACK(0x2c, 0x2c, 0x2c))
#define COL_TRACK   UI_DK(LCD_RGBPACK(0xc8, 0xc8, 0xc8), \
                        LCD_RGBPACK(0x40, 0x40, 0x40))
#define COL_ZERO    UI_DK(LCD_RGBPACK(0xa8, 0xa8, 0xa8), \
                        LCD_RGBPACK(0x60, 0x60, 0x60))
#define COL_BLUE    UI_DK(LCD_RGBPACK(0x1e, 0x6c, 0xdc), \
                        LCD_RGBPACK(0x62, 0xb0, 0xf6))
#define COL_KNOB    UI_DK(LCD_RGBPACK(0x70, 0x78, 0x88), \
                        LCD_RGBPACK(0xa8, 0xb0, 0xc0))
#define COL_GREY    UI_DK(LCD_RGBPACK(0x70, 0x70, 0x70), \
                        LCD_RGBPACK(0x98, 0x98, 0x98))
#define COL_HINT    UI_DK(LCD_RGBPACK(0x8c, 0x8c, 0x8c), \
                        LCD_RGBPACK(0x84, 0x84, 0x84))

enum { STEP_BAND, STEP_LEVEL, STEP_FREQ, STEP_WIDTH, STEPS };

struct ten {
    struct eqten_at at, at_stored;
    signed char gain[BANDS], stored[BANDS];
    int sel;
    int step;                   /* what the wheel sets, STEP_* */
    bool cmp;                   /* Compare: all flat */
    /* to draw and push: the readout; the plot's columns x0..x1-1; the hint */
    bool d_read, d_hint;
    int x0, x1;
    long last_frame;
};
_Static_assert(sizeof(struct ten) <= UI_ARENA_B_SETTING, "eqten: arena");

static void text(int cx, int y, int w, int font, unsigned col, const char *s)
{
    struct viewport vp;

    memset(&vp, 0, sizeof(vp));
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT;
    vp.flags = VP_DEFAULT_FLAGS;
    vp.drawmode = DRMODE_FG;
    vp.font = font;
    lcd_set_viewport(&vp);
    lcd_set_foreground(col);
    ui_paint_text_centre(cx, y, w, s);
    lcd_set_viewport(NULL);
}

static void draw_all(const struct ten *e)
{
    const struct ui_theme *t = ui_theme;
    const char *sep = str(LANG_IPODUI_DECIMAL_SEP);
    static const short hint[STEPS] = {
        LANG_IPODUI_EQTEN_HINT_BAND, LANG_IPODUI_EQTEN_HINT_LEVEL,
        LANG_IPODUI_EQTEN_HINT_FREQ, LANG_IPODUI_EQTEN_HINT_WIDTH };
    char buf[16];
    int i;

    lcd_set_viewport(NULL);
    lcd_set_foreground(COL_BG);
    lcd_fillrect(0, t->header_h, LCD_WIDTH, LCD_HEIGHT - t->header_h);
    if (e->cmp)
        text(LCD_WIDTH / 2, (READ_Y + VALUE_Y) / 2, LCD_WIDTH - 8,
             t->font_title, COL_GREY, str(LANG_IPODUI_EQED_COMPARE));
    else
    {
        static const short cap[3] = { LANG_IPODUI_EQED_CAP_LEVEL,
                                      LANG_IPODUI_EQED_CAP_FREQ,
                                      LANG_IPODUI_EQED_CAP_WIDTH };

        for (i = 0; i < 3; i++)
        {
            int x = LCD_WIDTH * (2 * i + 1) / 6, q = e->at.q[e->sel];
            bool on = e->step == STEP_LEVEL + i;

            text(x, READ_Y, 104, t->font_small, on ? COL_BLUE : COL_HINT,
                 str(cap[i]));
            if (i == 0)
                snprintf(buf, sizeof(buf), e->gain[e->sel] ? "%+d dB"
                         : "%d dB", e->gain[e->sel]);
            else if (i == 1)
                eqlab_fmt_hz(buf, sizeof(buf), e->at.hz[e->sel], sep);
            else
                snprintf(buf, sizeof(buf), "Q %d%s%d", q / 10, sep, q % 10);
            text(x, VALUE_Y, 104, t->font_title, on ? COL_BLUE : t->list_fg,
                 buf);
        }
    }
    lcd_set_foreground(COL_SEL);
    lcd_fillrect(e->sel * COL_W, PLOT_Y, COL_W, PLOT_H);
    lcd_set_foreground(COL_GRID);
    lcd_hline(0, LCD_WIDTH - 1, Y_ZERO - 6 * DB_PX);
    lcd_hline(0, LCD_WIDTH - 1, Y_ZERO + 6 * DB_PX);
    lcd_set_foreground(COL_ZERO);
    lcd_hline(0, LCD_WIDTH - 1, Y_ZERO);
    for (i = 0; i < BANDS; i++)
    {
        int x = i * COL_W + COL_W / 2;
        int y = Y_ZERO - (e->cmp ? 0 : e->gain[i]) * DB_PX;
        bool on = i == e->sel;

        lcd_set_foreground(COL_TRACK);
        lcd_fillrect(x - 1, Y_TOP, 3, Y_BOT - Y_TOP + 1);
        lcd_set_foreground(on && !e->cmp ? COL_BLUE : COL_KNOB);
        lcd_fillrect(x - 1, MIN(y, Y_ZERO), 3, MAX(y, Y_ZERO) - MIN(y, Y_ZERO)
                     + 1);
        lcd_fillrect(x - 9, y - 3, 19, 7);
        lcd_fillrect(x - 8, y - 4, 17, 9);
        eqlab_fmt_hz_short(buf, sizeof(buf), e->at.hz[i], sep);
        text(x, FREQ_Y, COL_W, on ? t->font_title : t->font_small,
             on ? COL_BLUE : COL_GREY, buf);
    }
    text(LCD_WIDTH / 2, HINT_Y, LCD_WIDTH - 4, t->font_small, COL_HINT,
         str(hint[e->step]));
}

static void ten_draw(struct ui_screen *s, unsigned dirty)
{
    struct ten *e = s->priv;

    if (dirty & (UI_DIRTY_BODY | UI_DIRTY_BAND))
    {
        draw_all(e);
        e->d_read = e->d_hint = false;
        e->x0 = e->x1 = 0;
    }
}

/* the readout and the columns of the bands a to b changed */
static void ten_dirty(struct ten *e, int a, int b)
{
    a *= COL_W;
    b = (b + 1) * COL_W;
    e->d_read = true;
    e->x0 = e->x1 > e->x0 ? MIN(e->x0, a) : a;
    e->x1 = MAX(e->x1, b);
}

/* Draws and pushes what changed, at most about 30 times a second */
static int ten_tick(struct ui_screen *s)
{
    struct ten *e = s->priv;
    long wait = e->last_frame + FRAME_TICKS - current_tick;

    if (!e->d_read && !e->d_hint)
        return TIMEOUT_BLOCK;
    if (wait > 0 && wait <= FRAME_TICKS)
        return wait;
    e->last_frame = current_tick;
    draw_all(e);
    if (e->d_read)
        ui_lcd_push("eqten", 0, ui_theme->header_h, LCD_WIDTH,
                    PLOT_Y - ui_theme->header_h);
    if (e->x1 > e->x0)
        ui_lcd_push("eqten", e->x0, PLOT_Y, e->x1 - e->x0, PLOT_H);
    if (e->d_hint)
        ui_lcd_push("eqten", 0, PLOT_Y + PLOT_H, LCD_WIDTH,
                    LCD_HEIGHT - PLOT_Y - PLOT_H);
    e->d_read = e->d_hint = false;
    e->x0 = e->x1 = 0;
    return TIMEOUT_BLOCK;
}

/* the hint, and the selected band's colours */
static void ten_mode(struct ten *e, int step)
{
    e->step = step;
    e->d_hint = true;
    ten_dirty(e, e->sel, e->sel);
}

static void ten_play(const struct ten *e)
{
    static const signed char flat[BANDS];

    ui_eq_ten_set(e->cmp ? flat : e->gain, &e->at);
}

static int ten_enter(struct ui_screen *s, const void *arg)
{
    struct ten *e = ui_arena_alloc(sizeof(*e));

    (void)arg;
    if (!e)
        return -1;
    memset(e, 0, sizeof(*e));
    ui_eq_ten_get(e->gain, &e->at);
    e->at_stored = e->at;
    memcpy(e->stored, e->gain, sizeof(e->stored));
    e->sel = 0;
    s->priv = e;
    s->title = str(LANG_IPODUI_EQ_TEN);
    s->header_w = 0;
    return 0;
}

static void ten_leave(struct ui_screen *s)
{
    struct ten *e = s->priv;

    if (e->cmp)
        ui_eq_ten_set(e->gain, &e->at);
    if (!memcmp(e->gain, e->stored, sizeof(e->gain))
        && !memcmp(&e->at, &e->at_stored, sizeof(e->at)))
        return;
    fe_settings_save();
    ui_log("eqten", "saved %s", (const char *)global_settings.ipodui_eq_ten);
    ui_log("eqten", "at %s", (const char *)global_settings.ipodui_eq_ten_at);
}

/* One detent on what the wheel sets. False: at its end. */
static bool ten_turn(struct ten *e, int d)
{
    int i = e->sel, v;

    if (e->step == STEP_LEVEL)
    {
        v = MIN(MAX(e->gain[i] + d, -EQTEN_MAX), EQTEN_MAX);
        if (v == e->gain[i])
            return false;
        e->gain[i] = v;
    }
    else if (e->step == STEP_FREQ)
    {
        v = eqten_hz_step(&e->at, i, d);
        if (v == e->at.hz[i])
            return false;
        e->at.hz[i] = v;
    }
    else
    {
        v = MIN(MAX(e->at.q[i] + d, EQTEN_Q_MIN), EQTEN_Q_MAX);
        if (v == e->at.q[i])
            return false;
        e->at.q[i] = v;
    }
    return true;
}

static enum ui_result ten_input(struct ui_screen *s, const struct ui_input *in)
{
    struct ten *e = s->priv;
    int d, v;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        if (!in->wheel_steps)
            return UI_HANDLED;
        d = in->wheel_steps > 0 ? 1 : -1;       /* one step per detent */
        if (e->step == STEP_BAND)
        {
            v = MIN(MAX(e->sel + d, 0), BANDS - 1);
            ten_dirty(e, MIN(v, e->sel), MAX(v, e->sel));
            e->sel = v;
            return UI_HANDLED;
        }
        if (!ten_turn(e, d))
            return UI_HANDLED;
        {
            if (e->cmp)
                ten_dirty(e, 0, BANDS - 1);
            else
                ten_dirty(e, e->sel, e->sel);
            e->cmp = false;
            ten_play(e);
        }
        return UI_HANDLED;
    case UI_KEY_SELECT:
        if (!in->release && in->long_press)
        {
            memset(e->gain, 0, sizeof(e->gain));
            eqten_at_octaves(&e->at);
            e->cmp = false;
            ten_mode(e, STEP_BAND);
            ten_dirty(e, 0, BANDS - 1);
            ten_play(e);
        }
        else if (in->release && !in->long_press)
            ten_mode(e, (e->step + 1) % STEPS);
        return UI_HANDLED;
    case UI_KEY_MENU:
        if (!in->release || in->long_press)
            return UI_HANDLED;
        if (e->step == STEP_BAND)
            return UI_POP;
        ten_mode(e, STEP_BAND);
        return UI_HANDLED;
    case UI_KEY_PLAY:
        if (in->release && !in->long_press)
        {
            e->cmp = !e->cmp;
            ten_dirty(e, 0, BANDS - 1);
            ten_play(e);
        }
        return UI_HANDLED;
    case UI_KEY_NEXT:
        if (in->release && !in->long_press && e->step == STEP_BAND)
        {
            if (e->cmp)                 /* what is saved is what plays */
            {
                e->cmp = false;
                ten_dirty(e, 0, BANDS - 1);
                ten_play(e);
            }
            ui_plname_open(UI_NAME_EQ, "", 0);
        }
        return UI_HANDLED;
    default:
        return UI_HANDLED;
    }
}

static const struct ui_screen_ops ui_eqten_screen = {
    .name    = "eqten",
    .enter   = ten_enter,
    .leave   = ten_leave,
    .draw    = ten_draw,
    .input   = ten_input,
    .timeout = NULL,
    .tick    = ten_tick,
};

int ui_eqten_open(void)
{
    return ui_push(&ui_eqten_screen, NULL);
}
