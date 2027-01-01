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
 * iPod UI shell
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
#ifndef IPODUI_SEARCH_H
#define IPODUI_SEARCH_H

#include <stdbool.h>
#include <stdint.h>

/* Phase 11 Search (docs/phase11-brief.md sections 3.1, 4.2). Contract,
 * committed before fan-out: search_core.c and library.c (L) implement
 * the functions, screens/search.c (U1) is the screen. */

#define SRCH_MAX_Q      32              /* folded bytes */
enum srch_kind { SRCH_ARTIST, SRCH_ALBUM, SRCH_SONG, SRCH_BOOK,
                 SRCH_EPISODE, SRCH_PLAYLIST, SRCH_KINDS };
#define SRCH_ROW(k, idx)   (((uint32_t)(k) << 29) | ((uint32_t)(idx) & 0x1fffffffu))
#define SRCH_ROW_KIND(r)   ((enum srch_kind)((uint32_t)(r) >> 29))
#define SRCH_ROW_IDX(r)    ((int32_t)((uint32_t)(r) & 0x1fffffffu))

/* The letter strip's characters, in wheel order (⚠️ S3: A-Z, the Cyrillic
 * letters of Russian, Ukrainian and Belarusian, then 0-9; clamped at both
 * ends, no wrap; NEXT adds a space, PREV deletes). The strip shows them in
 * upper case, and only those a title of the library can go on with. */
#define SRCH_LATIN_N    26
#define SRCH_CYR_N      38
#define SRCH_ALPHABET_N (SRCH_LATIN_N + SRCH_CYR_N + 10)

/* A set of the strip's letters, by their places */
struct srch_set {
    uint32_t w[(SRCH_ALPHABET_N + 31) / 32];
};
static inline bool srch_has(const struct srch_set *s, int i)
{
    return s->w[i >> 5] >> (i & 31) & 1;
}
/* Letter i, folded, as UTF-8 into out: its bytes (1 or 2) */
int  srch_letter_utf8(int i, char out[3]);
/* The place of the letter *utf8 begins with (either case; past it), or -1 */
int  srch_letter_at(const char **utf8);

struct srch_query {
    char    folded[SRCH_MAX_Q + 1];     /* NUL-terminated, words split by ' ' */
    uint8_t len;
};
/* pure (search_core.c; host-tested, ELF instruction-counted) */
int  srch_fold_query(const char *utf8, struct srch_query *q);   /* returns len */
bool srch_match(const char *hay, const struct srch_query *q);   /* word-prefix (⚠️ S1) */
bool srch_extends(const struct srch_query *prev, const struct srch_query *q);
/* Adds to set the letters hay can be found by after q's: those that follow
 * its last word where it matches, or with 'word' (a space was typed) those
 * that begin a later word. An empty q: every word's first letter. */
void srch_next(const char *hay, const struct srch_query *q, bool word,
               struct srch_set *set);

/* library.c (L). Search entry: loads the group kinds' precompute ROWS
 * (<= 4 section reads, no lib_open) into view-pool slack; returns a
 * handle, < 0 if nothing fits (group kinds then skipped, result capped). */
int  lib_search_begin(void);
void lib_search_end(void);               /* frees the ROWS and the result view */
/* Builds or refines THE one LIB_SEARCH view (returned; the same handle
 * every call). view >= 0 and srch_extends(prev, q): compacts view's rows
 * in place (the set only shrinks; no second view, no allocation).
 * Otherwise rebuilds it from the full sources. Yields every 4096 entries;
 * returns < 0 if 'cancel' says so or the tagcache generation changed
 * (caller retries). Never grows the pool while audio_status() != 0.
 * Rows sorted by sort key across kinds. *capped = true when rows were
 * dropped (the screen then shows "More..." last, ⚠️ S6). */
int  lib_search(const struct srch_query *q, int view, bool *capped,
                bool (*cancel)(void));
/* The letters the library's titles go on with after q (srch_next()): from
 * the view's rows, or every source when it holds no complete result (view
 * < 0, an empty q). RAM only; < 0 as lib_search(), set then unfinished. */
int  lib_search_letters(const struct srch_query *q, bool word, int view,
                        struct srch_set *set, bool (*cancel)(void));
/* Trace: "search q=<len> kind_n=<a>,<al>,<s>,<b>,<e> n=<rows> us=<t>
 *         yields=<y> refine=<0|1> cap=<0|n>" */

/* screens/search.c (U1), for the sim's "type" command: the place of
 * the boxed letter while the letter strip shows, else -1; and the wheel
 * steps from it to letter 'to', or SRCH_NO_LETTER if the strip hasn't it.
 * No side effects. */
#define SRCH_NO_LETTER  0x7fff
int  ui_search_strip_pos(void);
int  ui_search_strip_steps(int to);

#endif /* IPODUI_SEARCH_H */
