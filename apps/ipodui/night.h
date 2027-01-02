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
 * iPod UI shell: Night Mode (night.c)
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
#ifndef _IPODUI_NIGHT_H_
#define _IPODUI_NIGHT_H_

#include <stdbool.h>

enum { UI_NIGHT_OFF, UI_NIGHT_ON, UI_NIGHT_AUTO, UI_NIGHT_N };

int  ui_volume_limit(void);             /* dB: Volume Limit, or the night's */
void ui_night_volume(void);             /* Night Mode > Maximum Volume moved */
extern bool ui_night;                   /* it is night now */

/* Whether 'hour' (-1: the clock is not set) is in [from, until), which may
 * go past midnight; none is when both are the same */
static inline bool ui_night_hour(int hour, int from, int until)
{
    if (hour < 0 || from == until)
        return false;
    return from < until ? hour >= from && hour < until
                        : hour >= from || hour < until;
}

/* The main loop, every pass: a compare, and a look at the clock three
 * times a minute; 'now': at once (a setting changed). UI thread. */
void ui_night_poll(bool now);
/* Warm Tint, here or in Night Mode, moved */
void ui_night_tint(void);
/* the brightness for a setting of 'level' */
int  ui_night_brightness(int level);

#endif
