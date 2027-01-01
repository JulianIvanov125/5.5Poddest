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
#include <string.h>
#include "string-extra.h"       /* strcasecmp() */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "dir.h"
#include "ipodui/anim.h"        /* UPDATE_TRACE */
#include "ipodui/uilog.h"
#include "ipodui/lrc_index.h"

#define LRC_MAX 4096            /* 16 KB */

static uint32_t lrc_hash[LRC_MAX];
static volatile int lrc_n SHAREDBSS_ATTR;       /* set last */
static volatile bool lrc_ready SHAREDBSS_ATTR, lrc_full SHAREDBSS_ATTR;

/* FNV-1a; A-Z as a-z, as the file system compares */
static uint32_t name_hash(const char *s)
{
    uint32_t h = 2166136261u;

    for (; *s; s++)
    {
        unsigned char c = *s;

        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
        h = (h ^ c) * 16777619u;
    }
    return h;
}

enum lrc_has lrc_index_has(const char *name)
{
    uint32_t h = name_hash(name);
    int i;

    if (!lrc_ready)
        return LRC_LATER;
    for (i = 0; i < lrc_n; i++)
        if (lrc_hash[i] == h)
            return LRC_YES;
    return lrc_full ? LRC_LOOK : LRC_NO;
}

bool lrc_index_ready(void)
{
    return lrc_ready;
}

void lrc_index_stale(void)
{
    lrc_ready = false;
}

void lrc_index_service(bool (*stop)(void))
{
    struct dirent *e;
    long t0 = current_tick;
    bool full = false;
    int n = 0, seen = 0;
    DIR *d;

    if (lrc_ready)
        return;
    d = opendir(LRC_DIR);               /* none: an empty index */
    while (d && (e = readdir(d)) != NULL)
    {
        const char *dot = strrchr((const char *)e->d_name, '.');

        if ((++seen & 15) == 0)
        {
            yield();
            if (stop())
            {
                closedir(d);
                return;
            }
        }
        if (e->d_name[0] == '.' || !dot || strcasecmp(dot, ".lrc"))
            continue;
        if (n == LRC_MAX)
        {
            full = true;
            break;
        }
        lrc_hash[n++] = name_hash((const char *)e->d_name);
    }
    if (d)
        closedir(d);
    commit_dcache();                    /* the other core may look */
    lrc_n = n;
    lrc_full = full;
    lrc_ready = true;
    UPDATE_TRACE("lrc index n=%d seen=%d full=%d", n, seen, (int)full);
    ui_log("lrc", "index n=%d seen=%d ms=%ld", n, seen,
           (current_tick - t0) * (1000 / HZ));
}
