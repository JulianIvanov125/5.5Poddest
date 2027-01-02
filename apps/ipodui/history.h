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
#ifndef IPODUI_HISTORY_H
#define IPODUI_HISTORY_H

#include <stdbool.h>
#include <stdint.h>

/* Listening History: one 16-byte record a play, in a file a year. */
#define HISTORY_DIR     ROCKBOX_DIR "/history"
#define HISTORY_FIRST   2020            /* the years looked for */

struct history_rec {                    /* on disk, little endian */
    uint32_t when;                      /* local time, seconds from 1970 */
    uint32_t key[2];                    /* history_key(), low word first */
    uint16_t secs;                      /* heard */
    uint16_t flags;                     /* HISTORY_UNTIMED or 0 */
};
/* From another program's count (scripts/history_from_itunes.py): the time
 * is a later play's, so the hours of the day leave it out */
#define HISTORY_UNTIMED 1

/* A song by its names (any may be NULL): a new copy of the file, or a new
 * database, keeps its plays. Never 0. */
uint64_t history_key(const char *title, const char *artist,
                     const char *album);
/* Heard for long enough to count: half of it, or 4 minutes */
bool history_counts(unsigned long heard, unsigned long length);

void history_init(void);                /* at the shell's start */
void history_service(void);             /* writes when the disk turns */
void history_flush(void);               /* writes what waits, now */

/* A year's file: fd or < 0; then its records, up to max at a time, 0 at
 * the end. The caller closes it. */
int  history_open(int year);
int  history_read(int fd, struct history_rec *r, int max);
/* How many records a year has, or all years (0) */
int  history_count(int year);
/* The newest year with a file before 'year', or 0 */
int  history_year_before(int year);

/* A year's plays, or every year's (0), for good. False: something stayed. */
bool history_clear(int year);

#endif /* IPODUI_HISTORY_H */
