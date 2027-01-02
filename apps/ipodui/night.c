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
 * iPod UI shell: Night Mode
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

/* Settings > Appearance > Night Mode: while it is night the shell is dark,
 * the light is low and the wheel is silent. The settings themselves stay
 * as they are, so the morning finds them. On is night all day; Automatic
 * takes the hours From and Until off the clock. The idea is RockWheel's.
 *
 * The Warm Tint takes blue and some green out of all that the framebuffer
 * sends to the panel, covers too (lcd_set_tint()): Night Mode has a strength
 * of its own, Appearance the one for the rest of the day. The pictures the
 * video chip would draw by itself (the drifting covers, a long title, the
 * visualizer) are the CPU's meanwhile; a video keeps its colours.
 *
 * Trace: night <0|1> hour=<h>; tint=<per cent> */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "settings.h"
#include "timefuncs.h"
#include "backlight.h"
#include "lcd.h"
#include "ipodui/ipodui.h"
#include "ipodui/screen_stack.h"
#include "ipodui/anim.h"        /* UPDATE_TRACE */
#include "ipodui/theme.h"
#include "ipodui/rowart.h"
#include "ipodui/night.h"
#include "ipodui/volcurve.h"
#include "ipodui/mq_jobs.h"
#include "misc.h"               /* setvol() */

bool ui_night;
static long next_look;

static bool is_night(int hour)
{
    int from = global_settings.ipodui_night_from;
    int until = global_settings.ipodui_night_until;

    switch (global_settings.ipodui_night)
    {
    case UI_NIGHT_ON:
        return true;
    case UI_NIGHT_AUTO:
        return ui_night_hour(hour, from, until);
    default:
        return false;
    }
}

int ui_night_brightness(int level)
{
#ifdef HAVE_BACKLIGHT_BRIGHTNESS
    int low = MIN_BRIGHTNESS_SETTING
              + (MAX_BRIGHTNESS_SETTING - MIN_BRIGHTNESS_SETTING) / 6;

    return ui_night ? MIN(level, low) : level;
#else
    return level;
#endif
}

/* The most volume now, in dB: Volume Limit, at night Night Mode's too, the
 * last step of the volume bar that is not past it */
int ui_volume_limit(void)
{
    int lim = global_settings.volume_limit, step = VOL_STEPS - 1;
    int most = global_settings.ipodui_night_vol;

    if (!ui_night || most <= 0)
        return lim;
    while (step > 1 && vol_step_to_bar1024(step) > most * 1024 / 100)
        step--;
    return MIN(lim, vol_step_to_db(step));
}

/* The limit came, went or moved. What the evening took the morning gives
 * back, if the volume was left at the limit meanwhile */
void ui_night_volume(void)
{
    static int before, capped;
    static bool held;
    int lim = ui_volume_limit(), vol = global_status.volume;

    if (held && vol == capped && lim > vol)
        vol = before;
    else if (!held || vol != capped)
        before = vol;
    held = vol > lim;
    capped = MIN(vol, lim);
    if (capped != global_status.volume)
    {
        global_status.volume = capped;
        setvol();
        UPDATE_TRACE("night volume=%d", global_status.volume);
    }
}

/* the gains for 10, 20 ... 100 per cent (RockWheel's) */
static const unsigned char tints[][2] = {   /* green, blue */
    { 247, 227 }, { 239, 201 }, { 231, 178 }, { 224, 157 }, { 217, 138 },
    { 210, 121 }, { 203, 106 }, { 197,  92 }, { 191,  80 }, { 185,  68 },
};

void ui_night_tint(void)
{
#ifdef HAVE_LCD_TINT
    int level = ui_night && global_settings.ipodui_night_tint > 0
                ? global_settings.ipodui_night_tint
                : global_settings.ipodui_tint;
    int i = level / 10 - 1;
    bool change;

    if (i >= 0 && i < (int)ARRAYLEN(tints))
        change = lcd_set_tint(tints[i][0], tints[i][1]);
    else
        change = lcd_set_tint(256, 256);
    if (!change)
        return;
#ifdef HAVE_MQ_JOBS
    mqj_stop("tint");                   /* the chip's title knows none */
#endif
    lcd_update();                       /* the same picture, all of it */
    UPDATE_TRACE("tint=%d", level);
#endif
}

void ui_night_poll(bool now)
{
    struct tm *tm;
    bool night;

    if (!now && TIME_BEFORE(current_tick, next_look))
        return;
    next_look = current_tick + 20 * HZ;
    if (global_settings.ipodui_night == UI_NIGHT_OFF && !ui_night)
        return;
    tm = get_time();
    night = is_night(valid_time(tm) ? tm->tm_hour : -1);
    if (night == ui_night)
        return;
    ui_night = night;
    UPDATE_TRACE("night %d hour=%d", night, tm->tm_hour);
    ui_night_tint();
    ui_night_volume();
#ifdef HAVE_BACKLIGHT_BRIGHTNESS
    backlight_set_brightness(ui_night_brightness(global_settings.brightness));
#endif
    if (global_settings.ipodui_dark && !global_settings.ipodui_night_warm)
        return;                         /* dark already */
    ui_theme_colours();
    ui_rowart_recolour();
    ui_invalidate(UI_DIRTY_ALL);
}
