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
/* Cover Flow: the albums' covers side by side, turned with the wheel
 * (cflow_draw.h). The centre button turns the front cover over: its songs
 * are on the back. MENU turns it back. The idea of the back, and of
 * opening at the album that plays, is RockWheel's.
 *
 * Covers are read whole from Now Playing's pictures, one a frame. They
 * live in the menu art's two slots (ui_panel_lend()) and in the end of the
 * strip, whose start takes the picture as it is read and the columns as
 * they are drawn. Nothing is allocated.
 *
 * State: the screen arena (screen_stack.h). */
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "font.h"
#include "lang.h"
#include "viewport.h"
#include "audio.h"
#include "metadata.h"
#include "bmp.h"
#include "string-extra.h"
#include "ipodui/ipodui.h"
#include "ipodui/theme.h"
#include "ipodui/anim.h"
#include "ipodui/list.h"
#include "ipodui/library.h"
#include "ipodui/artcache.h"
#include "ipodui/preview.h"
#include "ipodui/cflow_draw.h"
#include "ipodui/screens/holdmenu.h"
#include "ipodui/screens/screens.h"

#define TEX_BYTES   (CF_TEX_PX * sizeof(np_px))
#define SLOT_TEX    5                       /* covers in a menu art slot */
#define STAGE       ((ARTCACHE_NP_ONE_READ + 511) & ~511)
#define STRIP_TEX   ((int)((UI_STRIP_SIZE - STAGE) / TEX_BYTES))
#define TEX_MAX     (2 * SLOT_TEX + 3)
#define NONE        (-1)

_Static_assert(SLOT_TEX * TEX_BYTES <= UI_PANEL_SLOT_SIZE, "covers in a slot");
_Static_assert(2 * SLOT_TEX + STRIP_TEX <= TEX_MAX, "the covers' table");
_Static_assert(CF_STRIP * CF_H * sizeof(np_px) <= STAGE, "the columns");
_Static_assert(CF_W == LCD_WIDTH, "the scene's width");

#define FLIP_TICKS  (HZ / 5)                /* the cover turns away ... */
#define CARD_TICKS  (HZ / 8)                /* ... and its back opens */
#define CARD_X      28
#define CARD_W      (LCD_WIDTH - 2 * CARD_X)
#define CARD_HEAD   38
#define CARD_ROWS   7
#define CARD_ROW_H  24

enum { FLOW, OPENING, OPEN, CLOSING };

struct cflow {
    int  view, count, gen;
    int  at;                    /* the album chosen */
    int  pos;                   /* the scene's place, CF_ONE an album */
    int  named;                 /* the album whose name is on screen */
    long frame;                 /* tick of the last frame */
    long poll;
    int  art_seq;
    unsigned char state;
    bool lists;                 /* the playlists (playlists.c) */
    bool rough;                 /* the picture at rest is still to come */
    long turn;                  /* tick the turn over began */
    /* the covers: album (NONE: free) and whether it is there. The last
     * place that is always kept holds the picture of an album without */
    short row[TEX_MAX];
    bool  there[TEX_MAX];
    signed char ntex, blank;
    bool  held;                 /* the memory is claimed (hold()) */
    np_px *mem[3];
    /* the back */
    struct ui_list list;
    int  songs;                 /* its view */
};

_Static_assert(sizeof(struct cflow) <= UI_ARENA_B_COVERFLOW, "coverflow: arena");

static int last_id = NONE;      /* the album left last (lib_id()) */

/* -- the covers' memory --------------------------------------------------- */

static np_px *tex_at(const struct cflow *c, int i)
{
    np_px *m = c->mem[i / SLOT_TEX];

    return i >= 2 * SLOT_TEX ? m + (STAGE + (i - 2 * SLOT_TEX) * TEX_BYTES)
                                   / sizeof(np_px)
                             : m + i % SLOT_TEX * CF_TEX_PX;
}

static bool usable(const struct cflow *c, int i)
{
    return c->mem[i / SLOT_TEX] != NULL && i != c->blank;
}

static void draw_blank(struct cflow *c)
{
    np_px *stage = c->mem[2];

    np_ph_decode(NPG_NOTE, stage);
    if (ui_theme->list_bg != LCD_WHITE)
        np_comp_ground(stage, ui_theme->list_bg);
    cf_tex_composed(tex_at(c, c->blank), stage);
}

/* Between hold() and let_go() the memory stays in place. What another
 * screen wrote over is read again. False: no strip, nothing to draw in */
static bool hold(struct cflow *c)
{
    int i, m;
    bool kept[3] = { false, false, false }, blank = false;

    if (c->held)
        return true;
    c->mem[2] = ui_strip_claim(UI_STRIP_OWNER_CFLOW, &kept[2]);
    if (!c->mem[2])
        return false;
    for (m = 0; m < 3; m++)
    {
        if (m < 2)
            c->mem[m] = ui_panel_lend(m, &kept[m]);
        if (kept[m] && c->mem[m])
            continue;
        for (i = m * SLOT_TEX; i < MIN((m + 1) * SLOT_TEX, TEX_MAX); i++)
            c->row[i] = NONE;
        blank |= m == 0;
    }
    if (!c->mem[0])
    {
        ui_strip_put();
        return false;
    }
    c->held = true;
    if (blank)
        draw_blank(c);
    return true;
}

static void let_go(struct cflow *c)
{
    if (!c->held)
        return;
    c->held = false;
    if (c->mem[1])
        ui_panel_lend_end(1);
    ui_panel_lend_end(0);
    ui_strip_put();
}

static int find(const struct cflow *c, int row)
{
    int i;

    for (i = 0; i < TEX_MAX; i++)
        if (c->row[i] == row && usable(c, i))
            return i;
    return NONE;
}

static int sides(const struct cflow *c)
{
    int i, n = 0;

    for (i = 0; i < TEX_MAX; i++)
        n += usable(c, i);
    return MIN((n - 1) / 2, CF_SIDE);
}

/* Album or playlist row's picture into the start of the strip */
static bool picture(struct cflow *c, int row, struct bitmap *bm)
{
    char path[MAX_PATH];
    uint64_t key;

    if (!c->lists)
        key = lib_art_key(c->view, row);
    else
    {
        key = ui_pl_flow_key(row, path, sizeof(path));
        if (path[0])                    /* one of its own */
        {
            bm->data = (unsigned char *)c->mem[2];
            return read_bmp_file(path, bm, STAGE,
                                 FORMAT_NATIVE | FORMAT_DITHER, NULL) > 0;
        }
    }
    return key && artcache_get(key, ARTCACHE_NOWPLAYING, bm, c->mem[2],
                               STAGE) == ARTCACHE_OK;
}

/* Reads one cover that is wanted and not there: those around the front
 * first, nearest first, then as many beyond as fit. True: one was read */
static bool fetch(struct cflow *c, int most)
{
    int mid = c->state == FLOW ? c->at : (c->pos + CF_ONE / 2) / CF_ONE;
    int d, k, i, row, slot, far;
    struct bitmap bm;

    for (d = 0; d <= most; d++)
        for (k = 0; k < (d ? 2 : 1); k++)
        {
            row = k ? mid - d : mid + d;
            if (row < 0 || row >= c->count || find(c, row) != NONE)
                continue;
            /* a playlist not read yet (a file, maybe long): at rest */
            if (c->lists && c->pos != c->at * CF_ONE
                && ui_pl_flow_songs(row) < 0)
                continue;
            for (i = 0, slot = NONE, far = d; i < TEX_MAX; i++)
            {
                int away = c->row[i] == NONE ? INT_MAX
                                             : abs(c->row[i] - mid);

                if (usable(c, i) && away > far)
                    far = away, slot = i;
            }
            if (slot == NONE)
                return false;           /* all of them nearer */
            c->row[slot] = row;
            c->there[slot] = false;
            memset(&bm, 0, sizeof(bm));
            if (!picture(c, row, &bm))
                return true;
            if (bm.width == NP_COMPOSED_W && bm.height == NP_COMPOSED_H)
            {
                if (ui_theme->list_bg != LCD_WHITE)
                    np_comp_ground((np_px *)bm.data, ui_theme->list_bg);
                cf_tex_composed(tex_at(c, slot), (np_px *)bm.data);
            }
            else if (bm.width > 0 && bm.height > 0)
                cf_tex_plain(tex_at(c, slot), (np_px *)bm.data, bm.width,
                             bm.height, ui_theme->list_bg);
            else
                return true;
            c->there[slot] = true;
            return true;
        }
    return false;
}

static int beyond(const struct cflow *c)
{
    int i, n = 0;

    for (i = 0; i < TEX_MAX; i++)
        n += usable(c, i);
    return (n - 1) / 2;
}

/* -- drawing -------------------------------------------------------------- */

/* The scene into the framebuffer. spin: the front cover's turn away */
static void draw_scene(struct cflow *c, int spin, bool smooth)
{
    struct cf_slide s[2 * CF_SIDE + 1];
    int mid = (c->pos + CF_ONE / 2) / CF_ONE, side = sides(c);
    int near = c->pos >= mid * CF_ONE ? 1 : -1, d, k, n = 0;
    struct viewport *old = lcd_set_viewport(NULL);

    for (d = 0; d <= side; d++)
        for (k = 0; k < (d ? 2 : 1); k++)
        {
            int row = k ? mid - d * near : mid + d * near, i;

            if (row < 0 || row >= c->count)
                continue;
            i = find(c, row);
            if (i == NONE || !c->there[i])
                i = c->blank;
            if (cf_place(&s[n], tex_at(c, i), row * CF_ONE - c->pos,
                         d ? 0 : spin))
                n++;
        }
    cf_draw((np_px *)FBADDR(0, ui_theme->header_h), LCD_WIDTH, 0, CF_W, s, n,
            ui_theme->list_bg, smooth, c->mem[2]);
    lcd_set_viewport(old);
}

static void centred(struct viewport *vp, const char *text)
{
    int w, h;

    lcd_set_viewport(vp);
    lcd_getstringsize(text, &w, &h);
    lcd_putsxy(w < vp->width ? (vp->width - w) / 2 : 0, 0, text);
}

/* The album's name and artist under the scene */
static void draw_name(struct cflow *c, int row)
{
    const struct ui_theme *t = ui_theme;
    struct viewport vp;
    char buf[LIB_CACHE_LEN];

    c->named = row;
    memset(&vp, 0, sizeof(vp));
    viewport_set_fullscreen(&vp, SCREEN_MAIN);
    vp.y = t->header_h + CF_H;
    vp.height = LCD_HEIGHT - vp.y;
    vp.bg_pattern = t->list_bg;
    vp.fg_pattern = t->list_fg;
    vp.drawmode = DRMODE_SOLID;
    lcd_set_viewport(&vp);
    lcd_clear_viewport();
    vp.x = 8;
    vp.width = LCD_WIDTH - 16;
    vp.height = 22;
    vp.drawmode = DRMODE_FG;
    vp.font = t->font_ui;
    if (row >= 0 && row < c->count)
    {
        if (c->lists)
            ui_pl_label(ui_pl_flow_name(row), buf, sizeof(buf));
        centred(&vp, c->lists ? buf
                              : lib_label(c->view, row, buf, sizeof(buf)));
        vp.y += 19;
        vp.fg_pattern = t->list_fg_sub;
        vp.font = t->font_small;
        if (!c->lists)
            centred(&vp, lib_sublabel(c->view, row, buf, sizeof(buf)));
        else if (ui_pl_flow_songs(row) >= 0)
        {
            snprintf(buf, sizeof(buf), str(LANG_IPODUI_N_SONGS),
                     ui_pl_flow_songs(row));
            centred(&vp, buf);
        }
    }
    else
        centred(&vp, str(LANG_IPODUI_NO_ALBUMS));
    lcd_set_viewport(NULL);
}

static int card_y(void)
{
    return ui_theme->header_h + 8;
}

#define CARD_H  (CARD_HEAD + CARD_ROWS * CARD_ROW_H)

/* The back of the cover, w wide so far; whole: with what is on it */
static void draw_card(struct cflow *c, int w, bool whole)
{
    const struct ui_theme *t = ui_theme;
    struct viewport vp;
    char buf[LIB_CACHE_LEN];
    int row = c->at;

    memset(&vp, 0, sizeof(vp));
    viewport_set_fullscreen(&vp, SCREEN_MAIN);
    vp.x = (LCD_WIDTH - w) / 2;
    vp.y = card_y();
    vp.width = w;
    vp.height = CARD_H;
    vp.drawmode = DRMODE_SOLID;
    vp.fg_pattern = t->list_sep;
    vp.bg_pattern = t->list_bg;
    lcd_set_viewport(&vp);
    lcd_clear_viewport();
    lcd_drawrect(0, 0, w, CARD_H);
    if (w > 4)
    {
        vp.fg_pattern = ui_accent(t->sel_bg);
        lcd_fillrect(1, 1, w - 2, CARD_HEAD - 1);
    }
    if (whole)
    {
        vp.x += 10;
        vp.width -= 20;
        vp.y += 3;
        vp.height = 22;
        vp.drawmode = DRMODE_FG;
        vp.fg_pattern = t->sel_fg;
        vp.bg_pattern = ui_accent(t->sel_bg);
        vp.font = t->font_ui;
        centred(&vp, lib_label(c->view, row, buf, sizeof(buf)));
        vp.y += 17;
        vp.height = 17;
        vp.font = t->font_small;
        vp.fg_pattern = t->sel_fg_sub;
        centred(&vp, lib_sublabel(c->view, row, buf, sizeof(buf)));
    }
    lcd_set_viewport(NULL);
}

static const char *song_label(int row, void *data, char *buf, size_t len)
{
    return lib_label(((struct cflow *)data)->songs, row, buf, len);
}

static bool song_chevron(int row, void *data)
{
    (void)row; (void)data;
    return false;
}

static void push_scene(struct cflow *c)
{
    (void)c;
    ui_lcd_push("cflow", 0, ui_theme->header_h, LCD_WIDTH, CF_H);
}

static void push_body(void)
{
    ui_lcd_push("cflow", 0, ui_theme->header_h, LCD_WIDTH,
                LCD_HEIGHT - ui_theme->header_h);
}

/* -- the album's songs ----------------------------------------------------- */

static void songs_close(struct cflow *c)
{
    if (c->songs > 0)
        lib_close(c->songs);
    c->songs = 0;
}

static bool songs_open(struct cflow *c)
{
    struct lib_filter f = LIB_FILTER_ANY;
    struct viewport vp;
    struct ui_row_style st;

    f.album = lib_id(c->view, c->at);
    if (f.album == -2)
        return false;
    c->songs = lib_open(LIB_SONGS, &f);
    if (c->songs <= 0 || lib_count(c->songs) <= 0)
    {
        songs_close(c);
        return false;
    }
    memset(&vp, 0, sizeof(vp));
    vp.x = CARD_X + 1;
    vp.y = card_y() + CARD_HEAD;
    vp.width = CARD_W - 2;
    vp.height = CARD_ROWS * CARD_ROW_H - 1;
    ui_list_init(&c->list, &vp, lib_count(c->songs), song_label, c);
    memset(&st, 0, sizeof(st));
    st.rows = CARD_ROWS;
    st.text_x = 8;
    ui_list_set_style(&c->list, &st);
    c->list.has_chevron = song_chevron;
    return true;
}

static void turn(struct cflow *c, int state)
{
    c->state = state;
    c->turn = c->frame = current_tick;
    ui_anim_begin();
    UPDATE_TRACE("cflow turn state=%d row=%d", state, c->at);
}

/* -- the albums ------------------------------------------------------------ */

static void reopen(struct cflow *c, int id, uint64_t key)
{
    struct lib_filter f = LIB_FILTER_ANY;
    int i, n;

    songs_close(c);
    if (c->view > 0)
        lib_close(c->view);
    c->gen = lib_generation();
    c->view = c->lists ? 0 : lib_open(LIB_ALBUMS, &f);
    c->count = c->lists ? ui_pl_flow_count()
               : c->view > 0 ? lib_count(c->view) : 0;
    c->state = FLOW;
    for (i = 0; i < TEX_MAX; i++)
        c->row[i] = NONE;
    n = id >= 0 && c->view > 0 ? lib_find(c->view, id) : NONE;
    for (i = 0; key && c->view > 0 && i < c->count; i++)
        if (lib_art_key(c->view, i) == key)
        {
            n = i;
            break;
        }
    c->at = MIN(MAX(n >= 0 ? n : c->at, 0), MAX(c->count - 1, 0));
    c->pos = c->at * CF_ONE;
    c->rough = true;
    UPDATE_TRACE("cflow %s=%d at=%d", c->lists ? "lists" : "albums",
                 c->count, c->at);
}

static int cflow_enter(struct ui_screen *s, const void *arg)
{
    struct cflow *c = ui_screen_alloc(s, sizeof(struct cflow));
    bool lists = s->ops == &ui_plflow_screen;
    const struct mp3entry *id3 = audio_status() ? audio_current_track() : NULL;

    if (!c)
        return -1;
    c->lists = lists;
    if (lists)
        c->at = (int)(intptr_t)arg;
    s->title = str(lists ? LANG_IPODUI_PLAYLISTS : LANG_IPODUI_COVER_FLOW);
    c->blank = SLOT_TEX - 1;            /* the first slot's last place */
    c->art_seq = artcache_commit_seq();
    reopen(c, last_id, id3 ? artcache_key_for_id3(id3) : 0);
    return 0;
}

static void cflow_leave(struct ui_screen *s)
{
    struct cflow *c = s->priv;

    let_go(c);
    songs_close(c);
    if (c->lists)
        ui_pl_flow_left(c->at);
    if (c->view > 0)
    {
        last_id = lib_id(c->view, c->at);
        lib_close(c->view);
    }
    ui_screen_free(s);
}

/* The whole body, at rest */
static void draw_all(struct cflow *c)
{
    int i;

    if (!hold(c))
        return;
    c->pos = c->at * CF_ONE;
    for (i = 0; i <= 2 * CF_SIDE; i++)
        if (!fetch(c, sides(c)))
            break;
    draw_name(c, c->at);
    draw_scene(c, c->state == OPEN ? CF_ONE : 0, true);
    c->rough = false;
    if (c->state == OPEN)
        draw_card(c, CARD_W, true);
    let_go(c);
    if (c->state == OPEN)               /* its rows take the strip */
        ui_list_draw(&c->list, c->list.vp.y, c->list.vp.height);
}

static void cflow_draw(struct ui_screen *s, unsigned dirty)
{
    struct cflow *c = s->priv;
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX], i, n;

    if (dirty & UI_DIRTY_BODY)
    {
        if (c->state == OPENING)
            c->state = OPEN;
        else if (c->state == CLOSING)
        {
            c->state = FLOW;
            songs_close(c);
        }
        draw_all(c);
    }
    else if ((dirty & UI_DIRTY_BAND) && c->state == OPEN)
        for (i = 0, n = ui_dirty_bands(y, h); i < n; i++)
            ui_list_draw(&c->list, y[i], h[i]);
}

/* A frame of the cover turning over, or back */
static int turn_tick(struct cflow *c)
{
    long all = FLIP_TICKS + CARD_TICKS, t = current_tick - c->turn;

    if (!ui_anim_frame_due())
        return UI_TICK_ANIM;
    if (t >= all)
    {
        if (c->state == CLOSING)
        {
            c->state = FLOW;
            songs_close(c);
        }
        else
            c->state = OPEN;
        ui_anim_frame();
        draw_all(c);
        push_body();
        return c->state == OPEN ? ui_list_tick(&c->list) : 1;
    }
    if (c->state == CLOSING)
        t = all - t;
    if (!hold(c))
        return UI_TICK_ANIM;
    fetch(c, sides(c));
    ui_anim_frame();
    draw_scene(c, MIN(t, FLIP_TICKS) * CF_ONE / FLIP_TICKS, false);
    draw_name(c, c->at);
    if (t > FLIP_TICKS)
        draw_card(c, MAX(CARD_W * (t - FLIP_TICKS) / CARD_TICKS, 2), false);
    let_go(c);
    push_body();
    return UI_TICK_ANIM;
}

static int cflow_tick(struct ui_screen *s)
{
    struct cflow *c = s->priv;
    int near, to = c->at * CF_ONE;

    if (c->gen != lib_generation() && lib_state() == LIB_READY)
    {
        reopen(c, c->view > 0 ? last_id : NONE, 0);
        ui_invalidate(UI_DIRTY_BODY);
        return 1;
    }
    if (c->state == OPENING || c->state == CLOSING)
        return turn_tick(c);
    if (c->state == OPEN)
        return ui_list_tick(&c->list);
    if (c->count == 0)
        return HZ;
    if (!c->lists)
        last_id = lib_id(c->view, c->at);

    if (c->pos != to)
    {
        long ms;

        if (!ui_anim_frame_due())
            return UI_TICK_ANIM;
        if (!hold(c))
            return HZ;
        ms = (current_tick - c->frame) * (1000 / HZ);
        c->frame = current_tick;
        /* so far away that nothing on the way would be seen: nearer */
        if (abs(to - c->pos) > 12 * CF_ONE)
            c->pos = to - (to > c->pos ? 12 : -12) * CF_ONE;
        c->pos = cf_glide(c->pos, to, MAX(ms, 10));
        c->rough = true;
        fetch(c, sides(c));
        ui_anim_frame();
        near = (c->pos + CF_ONE / 2) / CF_ONE;
        draw_scene(c, 0, false);
        if (near != c->named)
        {
            draw_name(c, near);
            push_body();
        }
        else
            push_scene(c);
        let_go(c);
        return UI_TICK_ANIM;
    }

    /* at rest: the covers still missing, the smooth picture, then the
     * covers beyond the edges, one a pass */
    if (artcache_commit_seq() != c->art_seq
        && !TIME_BEFORE(current_tick, c->poll))
    {
        int i;

        c->art_seq = artcache_commit_seq();
        c->poll = current_tick + HZ;
        for (i = 0; i < TEX_MAX; i++)   /* some may have a picture now */
            if (!c->there[i])
                c->row[i] = NONE;
        c->rough = true;
    }
    if (!hold(c))
        return HZ;
    if (fetch(c, sides(c)))
    {
        c->rough = true;
        let_go(c);
        return 1;
    }
    if (c->rough)
    {
        c->rough = false;
        draw_scene(c, 0, true);
        if (c->named != c->at)
            draw_name(c, c->at);
        push_body();
        let_go(c);
        return 1;
    }
    near = fetch(c, beyond(c)) ? 1 : HZ;
    let_go(c);
    return near;
}

static enum ui_result flow_input(struct cflow *c, const struct ui_input *in)
{
    int go = 0;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        go = in->wheel_steps;
        break;

    case UI_KEY_NEXT:
    case UI_KEY_PREV:
        return UI_IGNORED;              /* the song's, as everywhere */

    case UI_KEY_SELECT:
        if (c->count == 0 || (in->release && in->long_press))
            return UI_HANDLED;
        if (c->lists)
        {
            char name[MAX_PATH];

            /* copied out: playing allocates and yields */
            strlcpy(name, ui_pl_flow_name(c->at), sizeof(name));
            if (in->release)
                ui_pl_play(name);
            return UI_HANDLED;
        }
        if (in->long_press)
        {
            struct ui_hold_arg a;

            memset(&a, 0, sizeof(a));
            a.ctx = UI_HOLD_GROUP;
            a.view = c->view;
            a.idx = c->at;
            a.db_gen = ui_hold_db_gen();
            ui_hold_push(&a);
            return UI_HANDLED;
        }
        if (in->release && songs_open(c))
        {
            c->pos = c->at * CF_ONE;
            turn(c, OPENING);
        }
        return UI_HANDLED;

    default:
        return UI_IGNORED;
    }
    go = MIN(MAX(c->at + go, 0), MAX(c->count - 1, 0));
    if (go != c->at)
    {
        if (c->pos == c->at * CF_ONE)
        {
            c->frame = current_tick;
            ui_anim_begin();
        }
        c->at = go;
    }
    return UI_HANDLED;
}

static enum ui_result songs_input(struct cflow *c, const struct ui_input *in)
{
    int y[2], h[2], i, n;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        n = ui_list_move(&c->list, in->wheel_steps, y, h);
        for (i = 0; i < n; i++)
            ui_invalidate_band(y[i], h[i]);
        return UI_HANDLED;

    case UI_KEY_MENU:
        if (in->long_press || !in->release)
            return in->long_press ? UI_IGNORED : UI_HANDLED;
        turn(c, CLOSING);
        return UI_HANDLED;

    case UI_KEY_SELECT:
        if (in->release && !in->long_press)
        {
            if (lib_play(c->songs, c->list.selected, false) == 0)
                ui_show_wps();
        }
        else if (in->long_press && !in->release)
        {
            struct ui_hold_arg a;
            int id = lib_id(c->songs, c->list.selected);

            memset(&a, 0, sizeof(a));
            a.ctx = UI_HOLD_SONG;
            a.view = c->songs;
            a.idx = c->list.selected;
            a.tc_idx = id >= 0 ? id + 1 : 0;
            a.db_gen = ui_hold_db_gen();
            ui_hold_push(&a);
        }
        return UI_HANDLED;

    default:
        return UI_IGNORED;
    }
}

static enum ui_result cflow_input(struct ui_screen *s,
                                  const struct ui_input *in)
{
    struct cflow *c = s->priv;

    if (c->gen != lib_generation())
        return in->key == UI_KEY_MENU ? UI_IGNORED : UI_HANDLED;
    if (c->state == OPENING || c->state == CLOSING)
    {
        /* a key does not wait for the turn: it is over */
        c->state = c->state == OPENING ? OPEN : FLOW;
        if (c->state == FLOW)
            songs_close(c);
        ui_invalidate(UI_DIRTY_BODY);
    }
    return c->state == OPEN ? songs_input(c, in) : flow_input(c, in);
}

const struct ui_screen_ops ui_coverflow_screen = {
    .name    = "coverflow",
    .enter   = cflow_enter,
    .leave   = cflow_leave,
    .draw    = cflow_draw,
    .input   = cflow_input,
    .timeout = NULL,
    .tick    = cflow_tick,
};

/* Over the list of playlists below it (playlists.c); arg: which, 0-based */
const struct ui_screen_ops ui_plflow_screen = {
    .name    = "plflow",
    .enter   = cflow_enter,
    .leave   = cflow_leave,
    .draw    = cflow_draw,
    .input   = cflow_input,
    .timeout = NULL,
    .tick    = cflow_tick,
};
