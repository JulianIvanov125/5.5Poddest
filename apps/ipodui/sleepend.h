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
#ifndef IPODUI_SLEEPEND_H
#define IPODUI_SLEEPEND_H

#include <stdbool.h>

/* Sleep Timer > End of Song (of a book: End of Chapter). UI thread. */
bool ui_sleepend_arm(void);             /* false: nothing plays */
void ui_sleepend_cancel(void);
bool ui_sleepend_armed(void);
int  ui_sleepend_lang(void);            /* its name for what plays */
void ui_sleepend_poll(void);            /* each pass of the main loop */
int  ui_sleepend_wait(void);            /* ticks to the next, or -1 */

#endif /* IPODUI_SLEEPEND_H */
