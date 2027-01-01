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
 * iPod UI shell: which songs have a file in /Lyrics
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
#ifndef IPODUI_LRC_INDEX_H
#define IPODUI_LRC_INDEX_H

#include <stdbool.h>

/* The names in /Lyrics, in RAM. FAT looks for a name from a folder's first
 * entry on, so with 1,400 songs' lyrics (and as many "._" files from a Mac)
 * each look took up to seconds, two or three times a song, with the screen
 * standing still. The artwork thread reads the folder once, after the start
 * and after USB. */
#define LRC_DIR     "/Lyrics"

enum lrc_has { LRC_NO, LRC_YES, LRC_LATER, /* not read yet */
               LRC_LOOK };      /* more files than the index holds */

enum lrc_has lrc_index_has(const char *name);   /* no I/O */
bool lrc_index_ready(void);
void lrc_index_stale(void);     /* the folder may have changed */
/* Reads the folder if that is owed; 'stop' ends it early (again later) */
void lrc_index_service(bool (*stop)(void));

#endif /* IPODUI_LRC_INDEX_H */
