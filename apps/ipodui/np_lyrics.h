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
 * iPod UI shell: Now Playing lyrics wrapping (Phase 5)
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
#ifndef _IPODUI_NP_LYRICS_H_
#define _IPODUI_NP_LYRICS_H_

/* Pure C: no Rockbox headers, no statics, no allocation (host-tested by
 * tests/npscreen/test_lyrics.c). The text is the embedded lyrics as read
 * (UTF-8, <= NP_LYRICS_MAX bytes in the strip); the wrap result is one
 * uint16_t start offset per screen line (NP_LYRICS_LINES_MAX in the
 * strip). Widths come from a per-character callback (the font's advance
 * widths), so the same code runs on the host.
 *
 * Rules (frozen default 9.9, ⚠️): lines break at LF (CR, CRLF accepted),
 * then at the last space that fits; a word wider than the line breaks
 * between characters. Leading "[mm:ss.xx]" time tags of synchronised
 * (LRC-style) lyrics are skipped. Blank lines are kept (one empty line),
 * as they separate verses. */

#include <stdbool.h>
#include <stdint.h>

struct np_lyr_font {
    int (*advance)(void *ctx, unsigned cp);     /* px, >= 0 */
    void *ctx;
    int width;                                  /* line width, px */
};

/* Wraps text[0..len) into at most max_lines lines. starts[i] is the byte
 * offset of line i. Returns the number of lines (0 for empty text). Text
 * past max_lines is dropped (the caller logs). */
int np_lyrics_wrap(const char *text, int len, const struct np_lyr_font *f,
                   uint16_t *starts, int max_lines);

/* Line i's visible bytes: [*b, *e) without the line break, trailing
 * spaces and leading time tags. n = the count np_lyrics_wrap() returned. */
void np_lyrics_line(const char *text, int len, const uint16_t *starts,
                    int n, int i, int *b, int *e);

/* max(0, lines - visible): the scroll range for np_set_lyrics() */
static inline int np_lyrics_max_top(int lines, int visible)
{
    return lines > visible ? lines - visible : 0;
}

/* ---- synchronised lyrics (LRC) ------------------------------------------ */

/* Tells whether the text has the times of its lines ("[mm:ss.xx]" before two
 * lines or more), and if so makes it ready in place: the byte order mark,
 * and the header lines ("[ar:...]") go, and the times of single words
 * ("<mm:ss.xx>") become marks of NP_LYR_MARK bytes, which the functions
 * here know and np_lyrics_copy() leaves out. *offset gets the file's "[offset:ms]" (0 without one).
 * Returns the new length; text without times is left as it is. */
#define NP_LYR_MARK 4
int np_lyrics_prepare(char *text, int len, bool *synced, long *offset);

/* The line sung at 'ms': the first screen line of the paragraph with the
 * latest time <= ms, or -1 before the first one. *next gets the next time
 * after ms (-1: none). A line may have several times (a chorus). */
int np_lyrics_at(const char *text, int len, const uint16_t *starts, int n,
                 long ms, long *next);

/* The words sung at 'ms' of the paragraph that starts at line i end at the
 * byte returned: the first mark later than ms, or the paragraph's end. *next
 * gets that mark's time (-1: none). */
int np_lyrics_words(const char *text, int len, const uint16_t *starts, int n,
                    int i, long ms, long *next);

/* Copies text[b..e) without the marks, at most size - 1 bytes, and ends it.
 * Returns the length. */
int np_lyrics_copy(const char *text, int b, int e, char *buf, int size);

/* The screen lines [i, end) of the paragraph that starts at line i */
int np_lyrics_para_end(const char *text, const uint16_t *starts, int n,
                       int i);

/* The line the page shows first at the line sung, 'line' (-1: none yet):
 * itself, or the next one with words when it is a pause. *sung: whether it
 * is the line sung. */
int np_lyrics_follow_top(const char *text, int len, const uint16_t *starts,
                         int n, int line, bool *sung);

/* The height of the lines before line i, when a line takes lh px, a
 * paragraph's last one gap px more, and an empty line nothing */
int np_lyrics_y(const char *text, int len, const uint16_t *starts, int n,
                int i, int lh, int gap);

#endif /* _IPODUI_NP_LYRICS_H_ */
