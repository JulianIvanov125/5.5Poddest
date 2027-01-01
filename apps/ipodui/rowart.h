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
 * iPod UI shell: list-row art (thumbnail LRU, glyph tiles, unplayed dot)
 *
 * Copyright (C) 2026 prokopto-dev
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
#ifndef _IPODUI_ROWART_H_
#define _IPODUI_ROWART_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The art boxes of two-line list rows (docs/phase4b-brief.md, agent C).
 *
 * Memory: one movable core_alloc block, reserved by ui_rowart_init() at
 * shell start (before any playback; nothing is allocated later): an LRU
 * of ROWART_THUMBS thumbnails at the art cache's thumbnail size, a small
 * table of keys (with the "no art" and "not built yet" answers too), and
 * two glyph tiles in the art box size: the music note, drawn once at
 * init, and one for the list's own glyph (podcast, book or film), drawn when a
 * list first asks for a glyph other than the one it holds (a list shows
 * one of them, so the 6 KB of a third tile is not needed). UI thread only; pinned only while a thumbnail is read.
 *
 * Reads: a thumbnail is read from the art cache (artcache_get(), one
 * "art get" trace line each) only when a row is drawn at rest and its key
 * isn't in the table: never while gliding. Without the block, every box
 * draws its glyph and nothing is read. */

#define ROWART_THUMBS   16      /* at least; ROWART_THUMBS_MAX where the RAM
                                 * is free (ui_rowart_init()): a small
                                 * library's covers then all stay in RAM */
#define ROWART_THUMBS_MAX 512

enum ui_rowart_glyph { UI_GLYPH_NOTE, UI_GLYPH_PODCAST, UI_GLYPH_BOOK,
#ifdef HAVE_BCMFW_VIDEO
                       UI_GLYPH_FILM,   /* a movie or show with no poster */
#endif
};

bool ui_rowart_init(void);
void ui_rowart_recolour(void);           /* after ui_theme_colours() */              /* once, at shell start */

/* Draws the art box for 'key' (0: no art, the glyph) at x, y of the
 * current viewport, 'size' px square: the thumbnail (the art cache's
 * thumbnail size, which is the box), or the glyph tile while it has none. 'fetch': may read the art cache (at rest only). Returns false
 * when it drew the glyph for a key it has not looked up yet (a fetch
 * might find art), true otherwise. May yield when 'fetch' is set. */
bool ui_rowart_draw(uint64_t key, enum ui_rowart_glyph glyph, int x, int y,
                    int size, bool fetch);

/* A list's own pictures: a key with this tag is a BMP file of the box's
 * size, whose name 'path' gives (false: not one of its keys, which are
 * looked up as any other). Set by the list while it is open, NULL after. */
#define ROWART_FILE_KEY(n)  (0x504cULL << 48 | (uint32_t)(n))
#define ROWART_IS_FILE(key) ((key) >> 32 == 0x504cULL << 16)
void ui_rowart_set_files(bool (*path)(uint64_t key, char *buf, size_t len));

/* A picture made of two to four covers (a playlist's albums): a key with
 * this tag, whose covers 'covers' gives, 0 after the last. None of its
 * covers built yet: as a cover not built. Set and cleared as the above. */
#define ROWART_SET_KEY(n)   (0x504dULL << 48 | (uint32_t)(n))
#define ROWART_IS_SET(key)  ((key) >> 32 == 0x504dULL << 16)
void ui_rowart_set_sets(bool (*covers)(uint64_t key, uint64_t cover[4]));

/* What is known of 'key' in RAM: 1 its thumbnail, 0 it has none (or none
 * built yet, or no block), -1 not looked up. Reads nothing. */
int ui_rowart_known(uint64_t key);

/* Thumbnails held at most (0: no block). */
int ui_rowart_capacity(void);

/* At rest: looks 'key' up (and reads its thumbnail) ahead of its row being
 * drawn, or marks it recently used. Returns false when its art is not
 * built yet (reading further ahead would only push the visible rows out of
 * the builder's hints). May yield. */
bool ui_rowart_prefetch(uint64_t key);

/* At rest, about once a second: true if the art builder committed its
 * index since the last call (artcache_commit_seq(), F9) and some keys it
 * hadn't built were forgotten (redraw rows showing a glyph to pick their
 * art up). One volatile read when nothing changed. */
bool ui_rowart_poll(void);

/* Forgets every key (the library was rebuilt). */
void ui_rowart_flush(void);

/* The blue "unplayed" disc, 10 px, its top-left at x, y of the current
 * viewport; anti-aliased over the list background, or over the selection
 * bar of a row 'row_h' px tall when 'sel' (then white). Its left half only
 * for one left part-way. */
void ui_rowart_dot(int x, int y, int row_h, bool sel, bool half);
#define UI_ROWART_DOT_D 10

#endif /* _IPODUI_ROWART_H_ */
