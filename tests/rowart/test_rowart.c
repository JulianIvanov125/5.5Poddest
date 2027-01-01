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

/* Host test of the list covers' RAM table (apps/ipodui/rowart.c): a small
 * library's covers are read once, the visible ones are never dropped by
 * reading ahead, and a large library keeps the small table. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rowart_host.h"
static long entries; static size_t avail; static int reads, seq, bad, pending_from = 1 << 30;
static fb_data shown[55 * 55]; static bool is_glyph;
static struct ui_theme th_ = { .art_box = 55 }; struct ui_theme *ui_theme = &th_;
const struct artcache_dim artcache_sizes[1] = { { 55, 55 } };
static void *blk;
int core_alloc(size_t n) { blk = malloc(n); memset(blk, 0xa5, n); return 1; }
void *core_get_data(int h) { (void)h; return blk; }
size_t core_allocatable(void) { return avail; }
long tagcache_ui_disk_entries(void) { return entries; }
int artcache_commit_seq(void) { return seq; }
int artcache_state(uint64_t k) { return k % 10 == 7 ? ARTCACHE_NOART : (long)k >= pending_from ? ARTCACHE_PENDING : ARTCACHE_OK; }
int artcache_get(uint64_t k, int s, struct bitmap *bm, void *buf, size_t n)
{ (void)s; fb_data *p = buf; reads++; for (size_t i = 0; i < n / 2; i++) p[i] = (fb_data)k; bm->width = bm->height = 55; return ARTCACHE_OK; }
void lcd_bitmap_part(const fb_data *src, int a, int b, int st, int x, int y, int w, int h)
{ (void)a; (void)b; (void)x; (void)y; (void)st; memcpy(shown, src, (size_t)w * h * 2); }
/* a list's own pictures: file 1 is good, 2 has another size, 3 is not there */
static bool a_file(uint64_t k, char *buf, size_t n)
{ return k == ROWART_FILE_KEY(9) ? false : snprintf(buf, n, "%d", (int)(uint32_t)k) > 0; }
int read_bmp_file(const char *f, struct bitmap *bm, int max, int format, const void *c)
{ int i = atoi(f); (void)format; (void)c; reads++; if (i == 3) return -1; bm->width = 55; bm->height = i == 2 ? 20 : 55;
  for (int j = 0; j < max / 2; j++) ((fb_data *)bm->data)[j] = 0x1234; return max; }
/* a picture of covers: set N is of the covers of[N], 0 after the last */
static const uint64_t of[][4] = { { 0 }, { 1, 2, 3, 4 }, { 1, 2, 3 }, { 1, 2 }, { 7, 2, 17, 4 }, { 7, 17 }, { 1, 6001 }, { 1, 17 } };
static bool a_set(uint64_t k, uint64_t c[4]) { memcpy(c, of[(uint32_t)k], 32); return true; }
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
static void draw(uint64_t k, bool fetch, bool want)
{
    bool r = ui_rowart_draw(k, UI_GLYPH_NOTE, 0, 0, 55, fetch);
    CHECK(r == want, "key %lu: %d", (unsigned long)k, r);
    if (r && k % 10 != 7 && (long)k < pending_from) CHECK(shown[0] == (fb_data)k && shown[3024] == (fb_data)k, "key %lu shows %d", (unsigned long)k, shown[0]);
}
int main(int c, char **v)
{
    bool small = c > 1 && !strcmp(v[1], "small"); uint64_t k; int i;
    entries = small ? 1407 : 60000; avail = 27u << 20;
    if (c > 1 && !strcmp(v[1], "tight")) { entries = 1407; avail = 17u << 20; }
    ui_rowart_init(); printf("%s: capacity %d\n", c > 1 ? v[1] : "large", ui_rowart_capacity());
    if (small)
    {
        CHECK(ui_rowart_capacity() == 512, "capacity");
        for (k = 1; k <= 439; k++) CHECK(ui_rowart_prefetch(k), "prefetch");
        i = reads;
        for (k = 1; k <= 439; k++) draw(k, false, true);        /* gliding: no stand-in */
        for (k = 439; k; k--) draw(k, true, true);
        CHECK(reads == i, "read again: %d", reads - i);
        for (k = 1000; k < 1300; k++) { draw(5, false, true); ui_rowart_prefetch(k); }  /* another list */
        draw(5, false, true);
        pending_from = 5000; CHECK(!ui_rowart_prefetch(5001), "pending"); draw(5001, false, true);
        pending_from = 1 << 30; seq++; CHECK(ui_rowart_poll(), "poll"); draw(5001, false, false); draw(5001, true, true);
        ui_rowart_flush(); draw(5, false, false);
    }
    if (small)
    {
        ui_rowart_set_files(a_file); ui_rowart_draw(ROWART_FILE_KEY(1), UI_GLYPH_NOTE, 0, 0, 55, true);
        CHECK(shown[0] == 0x1234 && shown[3024] == 0x1234, "own picture");
        for (k = 2; k <= 3; k++) { ui_rowart_draw(ROWART_FILE_KEY(k), UI_GLYPH_NOTE, 0, 0, 55, true); CHECK(shown[0] != 0x1234, "bad file %d shown", (int)k); }
        i = reads; ui_rowart_set_files(NULL); ui_rowart_draw(ROWART_FILE_KEY(1), UI_GLYPH_NOTE, 0, 0, 55, true);
        CHECK(reads == i && shown[0] == 0x1234, "held after the list closed");
        ui_rowart_set_files(a_file); draw(ROWART_FILE_KEY(9), true, true);      /* an album's key with the tag */
        ui_rowart_set_files(NULL);
    }
    ui_rowart_set_sets(a_set);
    {
        /* corners: top left, top right, bottom left, bottom right */
        static const int want[][5] = { { 1, 1, 2, 3, 4 }, { 2, 1, 2, 1, 3 }, { 3, 1, 2, 1, 2 }, { 4, 2, 4, 2, 4 }, { 7, 1, 1, 1, 1 } };
        pending_from = 6000;
        for (i = 0; i < 5; i++)
        {
            int *w = (int *)want[i];
            CHECK(ui_rowart_draw(ROWART_SET_KEY(w[0]), UI_GLYPH_NOTE, 0, 0, 55, true), "set %d", w[0]);
            CHECK(shown[0] == w[1] && shown[54] == w[2] && shown[54 * 55] == w[3] && shown[3024] == w[4],
                  "set %d: %d %d %d %d", w[0], shown[0], shown[54], shown[54 * 55], shown[3024]);
        }
        CHECK(ui_rowart_prefetch(ROWART_SET_KEY(5)) && ui_rowart_known(ROWART_SET_KEY(5)) == 0, "a set of no covers");
        CHECK(!ui_rowart_prefetch(ROWART_SET_KEY(6)) && ui_rowart_known(ROWART_SET_KEY(6)) == 0, "a set not built");
        pending_from = 1 << 30; seq++; CHECK(ui_rowart_poll(), "poll");
        CHECK(ui_rowart_prefetch(ROWART_SET_KEY(6)) && ui_rowart_known(ROWART_SET_KEY(6)) == 1, "a set built since");
        i = reads; CHECK(ui_rowart_prefetch(ROWART_SET_KEY(1)) && reads == i, "a set read again");
        ui_rowart_set_sets(NULL); ui_rowart_flush();
    }
    if (small) ;
    else if (c == 1) CHECK(ui_rowart_capacity() == 16, "capacity");
    else CHECK(ui_rowart_capacity() < 512 && ui_rowart_capacity() >= 16, "capacity");
    for (i = 0; i < 20000; i++) draw(1 + rand() % 900, true, true);
    printf("rowart: %d failure(s)\n", bad); return bad != 0;
}
