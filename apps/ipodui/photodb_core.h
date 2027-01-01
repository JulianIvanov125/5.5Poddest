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
#ifndef _IPODUI_PHOTODB_CORE_H_
#define _IPODUI_PHOTODB_CORE_H_

#include <stdbool.h>
#include <stdint.h>

/* The photos a computer synced: /Photos/Photo Database names the albums
 * and says where each picture lies in /Photos/Thumbs/F<format>_<n>.ithmb
 * (raw RGB565). The record layouts are the ones libgpod documents; which
 * formats to show comes from RockWheel's Photos.
 *
 * The database takes about 1 KB a photo, so it is read once after a sync
 * into a small index, which the screens then read a page of at a time:
 *   struct pdb_head, 'albums' of struct pdb_album, 'photos' of
 *   struct pdb_photo (album by album, in the album's order).
 * Both files are little-endian, as the iPod is. */

#define PDB_FULL        1024            /* the whole screen */
#define PDB_FULL_W      320
#define PDB_FULL_H      240
#define PDB_THUMB       1036
#define PDB_THUMB_W     50
#define PDB_THUMB_H     41
#define PDB_MAGIC       0x31584850u     /* "PHX1" */
#define PDB_ALBUMS_MAX  40
#define PDB_NAME_MAX    64

struct pdb_head {
    uint32_t magic, size, stamp;        /* the database it was made from */
    uint32_t albums, photos;
};

struct pdb_album {
    char     name[PDB_NAME_MAX];        /* UTF-8; "" for all the photos */
    uint32_t first, count;              /* of the index's photos */
};

struct pdb_photo {
    uint32_t thumb, full;               /* where in the files they start */
    uint8_t  thumb_file, full_file;     /* F1036_<n>.ithmb; 0: none */
    uint16_t spare;
};

struct pdb_io {
    void *ctx;
    /* 'len' bytes at 'pos' of the database; false: not all there */
    bool (*read)(void *ctx, uint32_t pos, void *buf, uint32_t len);
    bool (*write)(void *ctx, const void *buf, uint32_t len);
};

/* Reads the database ('size' bytes) and writes its index. 'work' (4-byte
 * aligned) holds 16 bytes a photo while it runs; photos beyond it are left
 * out. Returns the photos known, or < 0: a file this can't read. */
int pdb_build(const struct pdb_io *io, uint32_t size, uint32_t stamp,
              void *work, uint32_t work_size);

#endif /* _IPODUI_PHOTODB_CORE_H_ */
