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

/* RockWheel's folders are directories of the card; here a playlist's file
 * name is only noted with its folder (plfolder.h). */
#include "config.h"
#include <stdint.h>
#include <string.h>
#include "string-extra.h"
#include "file.h"
#include "rbpaths.h"
#include "system.h"
#include "crc32.h"
#include "ipodui/safefile.h"
#include "ipodui/sortkey.h"
#include "ipodui/plfolder.h"

#define PLF_FILE    ROCKBOX_DIR "/plfolders.dat"
#define PLF_TMP     ROCKBOX_DIR "/plfolders.tmp"
#define PLF_OLD     ROCKBOX_DIR "/plfolders.old"
#define PLF_MAGIC   0x31464c50u         /* "PLF1" */

static struct {
    uint32_t magic;
    uint32_t crc;                       /* of what follows */
    int32_t  folders, files;
    char     name[PLF_MAX][PLF_NAME];
    uint32_t file[PLF_FILES];           /* a hash of its name */
    unsigned char in[PLF_FILES];        /* its folder */
} d;
static bool loaded;

static uint32_t sum(void)
{
    const char *from = (const char *)&d.folders;

    return crc_32(from, (const char *)(&d + 1) - from, 0);
}

static void load(void)
{
    int fd;

    if (loaded)
        return;
    loaded = true;
    safefile_recover(PLF_FILE, PLF_TMP, PLF_OLD);
    fd = open(PLF_FILE, O_RDONLY);
    if (fd >= 0)
    {
        if (read(fd, &d, sizeof(d)) != (ssize_t)sizeof(d)
            || d.magic != PLF_MAGIC || d.crc != sum()
            || d.folders < 0 || d.folders > PLF_MAX
            || d.files < 0 || d.files > PLF_FILES)
            memset(&d, 0, sizeof(d));
        close(fd);
    }
    d.magic = PLF_MAGIC;
}

static bool save(void)
{
    int fd = open(PLF_TMP, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    bool ok;

    if (fd < 0)
        return false;
    d.crc = sum();
    ok = write(fd, &d, sizeof(d)) == (ssize_t)sizeof(d);
    ok = fsync(fd) == 0 && ok;
    ok = close(fd) == 0 && ok;
    if (ok && safefile_replace(PLF_TMP, PLF_FILE, PLF_OLD) >= 0)
        return true;
    safefile_remove(PLF_TMP, PLF_FILE);
    return false;
}

static uint32_t hash(const char *file)
{
    return crc_32(file, strlen(file), 0);
}

static int find(const char *file)
{
    uint32_t h = hash(file);
    int i;

    load();
    for (i = 0; i < d.files; i++)
        if (d.file[i] == h)
            return i;
    return -1;
}

int ui_plf_count(void)
{
    load();
    return d.folders;
}

const char *ui_plf_name(int k)
{
    return k >= 0 && k < ui_plf_count() ? d.name[k] : "";
}

int ui_plf_of(const char *file)
{
    int i = find(file);

    return i >= 0 && d.in[i] < d.folders ? d.in[i] : -1;
}

/* Folder k's name, put where it belongs: its place then, the others' and
 * those of the files in them follow */
static int place(int k, const char *name)
{
    char x[PLF_NAME];
    int to, i;

    strlcpy(x, name, sizeof(x));
    for (to = i = 0; i < d.folders; i++)
        if (i != k && ui_casefold_cmp(d.name[i], x) < 0)
            to++;
    if (to > k)
        memmove(d.name[k], d.name[k + 1], (to - k) * PLF_NAME);
    else
        memmove(d.name[to + 1], d.name[to], (k - to) * PLF_NAME);
    memcpy(d.name[to], x, PLF_NAME);
    for (i = 0; i < d.files; i++)
        if (d.in[i] == k)
            d.in[i] = to;
        else if (d.in[i] > k && d.in[i] <= to)
            d.in[i]--;
        else if (d.in[i] < k && d.in[i] >= to)
            d.in[i]++;
    return to;
}

static bool taken(const char *name, int but)
{
    int i;

    for (i = 0; i < ui_plf_count(); i++)
        if (i != but && ui_casefold_cmp(d.name[i], name) == 0)
            return true;
    return false;
}

int ui_plf_add(const char *name, int *k)
{
    if (taken(name, -1))
        return 1;
    if (d.folders == PLF_MAX)
        return -1;
    *k = place(d.folders++, name);
    return save() ? 0 : -1;
}

int ui_plf_rename(int *k, const char *name)
{
    if (taken(name, *k))
        return 1;
    if (*k < 0 || *k >= d.folders)
        return -1;
    *k = place(*k, name);
    return save() ? 0 : -1;
}

static void drop_file(int i)
{
    d.files--;
    d.file[i] = d.file[d.files];
    d.in[i] = d.in[d.files];
}

void ui_plf_delete(int k)
{
    int i;

    if (k < 0 || k >= ui_plf_count())
        return;
    for (i = d.files - 1; i >= 0; i--)
        if (d.in[i] == k)
            drop_file(i);
        else if (d.in[i] > k)
            d.in[i]--;
    d.folders--;
    memmove(d.name[k], d.name[k + 1], (d.folders - k) * PLF_NAME);
    save();
}

void ui_plf_move(const char *file, int k)
{
    int i = find(file);

    if (i >= 0)
        drop_file(i);
    if (k >= 0 && k < d.folders)
    {
        if (d.files == PLF_FILES)
        {                               /* one that is gone, most likely */
            memmove(d.file, d.file + 1, (PLF_FILES - 1) * sizeof(d.file[0]));
            memmove(d.in, d.in + 1, PLF_FILES - 1);
            d.files--;
        }
        d.file[d.files] = hash(file);
        d.in[d.files++] = k;
    }
    else if (i < 0)
        return;
    save();
}

void ui_plf_file_renamed(const char *from, const char *to)
{
    int i = find(from);

    if (i < 0)
        return;
    d.file[i] = hash(to);
    save();
}
