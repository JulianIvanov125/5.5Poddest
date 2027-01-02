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
 * iPod UI shell: playlist folders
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

#ifndef _IPODUI_PLFOLDER_H_
#define _IPODUI_PLFOLDER_H_

#include <stdbool.h>

/* Folders of the Playlists list. They are the list's only: the files stay
 * where they are, a synced playlist's too, so nothing that plays, edits or
 * syncs one has to know. Kept in ROCKBOX_DIR/plfolders.dat. UI thread. */
#define PLF_MAX     16          /* folders */
#define PLF_NAME    48          /* bytes of a name, its end too */
#define PLF_FILES   96          /* playlists in folders */

int  ui_plf_count(void);
const char *ui_plf_name(int k);
int  ui_plf_of(const char *file);       /* its folder, or -1 */
/* 0; 1: there is one of this name; -1: no room, or not written.
 * add: *k the new one, rename: *k its new place (they are in the order of their names). */
int  ui_plf_add(const char *name, int *k);
int  ui_plf_rename(int *k, const char *name);
void ui_plf_delete(int k);              /* its playlists are in none then */
void ui_plf_move(const char *file, int k);      /* -1: out of its folder */
void ui_plf_file_renamed(const char *from, const char *to);

#endif
