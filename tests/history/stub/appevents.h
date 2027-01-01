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

/* host stub for tests/history */
#ifndef HISTORY_STUB_APPEVENTS_H
#define HISTORY_STUB_APPEVENTS_H
enum { PLAYBACK_EVENT_TRACK_CHANGE, PLAYBACK_EVENT_TRACK_FINISH };
#define TEF_REWIND 4
struct mp3entry;
struct track_event { unsigned int flags; struct mp3entry *id3; };
void add_event(int id, void (*f)(unsigned short, void *));
int fdprintf(int fd, const char *fmt, ...);
bool tagcache_ui_resumes(const struct mp3entry *id3);
#endif
