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
/* Smart Mixes: songs with something in common (library.h lib_mixes()), as
 * a list like the playlists': the cover of the song of it played most, the
 * mix's name and its number of songs. The centre button plays it shuffled.
 * The user's own smart playlists (smart.c) are first; the last row makes one.
 * The idea and the kinds are RockWheel's.
 *
 * State: the screen arena (screen_stack.h). */
#include "config.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "lang.h"
#include "ipodui/ipodui.h"
#include "ipodui/theme.h"
#include "ipodui/anim.h"
#include "ipodui/list.h"
#include "ipodui/library.h"
#include "ipodui/rowart.h"
#include "ipodui/screens/screens.h"

struct mixes {
    struct ui_list list;
    struct lib_mix mix[LIB_MIX_MAX];
    int  n, gen;                /* lib_generation() of them */
    int  seen;                  /* ui_smart_changes() */
    int  own;                   /* the user's smart playlists: rows 0.. */
    struct { int songs, rep; } mine[UI_SMART_MAX];
    long next_art_poll;         /* tick of the next art builder check */
};

_Static_assert(sizeof(struct mixes) <= UI_ARENA_B_MIXES, "mixes: arena");

static const char *mix_label(int row, void *data, char *buf, size_t len)
{
    const struct mixes *p = data;
    const struct lib_mix *m = &p->mix[row - p->own];
    char genre[LIB_CACHE_LEN];

    if (row < p->own)
        return ui_smart_name(ui_smart_get(row), buf, len);
    if (row - p->own >= p->n)
        return str(LANG_IPODUI_SMART_NEW);
    switch (m->kind)
    {
    case LIB_MIX_ADDED:
        return str(LANG_IPODUI_RECENTLY_ADDED);
    case LIB_MIX_TOP:
        return str(LANG_IPODUI_MIX_TOP);
    case LIB_MIX_FORGOTTEN:
        return str(LANG_IPODUI_MIX_FORGOTTEN);
    case LIB_MIX_NEVER:
        return str(LANG_IPODUI_MIX_NEVER);
    case LIB_MIX_GENRE:
        snprintf(buf, len, str(LANG_IPODUI_MIX_OF_GENRE),
                 lib_mix_genre(m, genre, sizeof(genre)));
        return buf;
    default:
        snprintf(buf, len, str(LANG_IPODUI_MIX_OF_DECADE), m->value);
        return buf;
    }
}

static const char *mix_sublabel(int row, void *data, char *buf, size_t len)
{
    const struct mixes *p = data;

    if (row - p->own >= p->n)
        return NULL;
    snprintf(buf, len, str(LANG_IPODUI_N_SONGS),
             row < p->own ? p->mine[row].songs : p->mix[row - p->own].songs);
    return buf;
}

static bool mix_thumb(int row, void *data, int size, bool fetch)
{
    const struct mixes *p = data;

    int rep = row < p->own ? p->mine[row].rep
              : row - p->own < p->n ? p->mix[row - p->own].rep : -1;

    return ui_rowart_draw(rep >= 0 ? lib_track_art_key(rep) : 0,
                          UI_GLYPH_NOTE, 0, 0, size, fetch);
}

static bool mix_chevron(int row, void *data)
{
    const struct mixes *p = data;

    return row < p->own || row - p->own >= p->n;
}

static int mix_read(struct mixes *p)
{
    int i;

    p->gen = lib_generation();
    p->n = lib_mixes(p->mix);
    p->own = ui_smart_count();
    p->seen = ui_smart_changes();
    for (i = 0; i < p->own; i++)
        p->mine[i].songs = lib_smart_count(ui_smart_get(i), &p->mine[i].rep);
    return p->own + p->n + 1;
}

static int mix_enter(struct ui_screen *s, const void *arg)
{
    const struct ui_theme *t = ui_theme;
    struct mixes *p = ui_screen_alloc(s, sizeof(struct mixes));
    struct viewport vp;
    struct ui_row_style st;
    int rows;

    if (!p)
        return -1;
    s->title = arg ? arg : str(LANG_IPODUI_SMART_MIXES);
    rows = mix_read(p);
    memset(&vp, 0, sizeof(vp));
    vp.y = t->header_h;
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT - t->header_h;
    ui_list_init(&p->list, &vp, rows, mix_label, p);
    memset(&st, 0, sizeof(st));
    st.rows = t->list_rows_art;
    st.thumb = t->art_box;
    st.text_x = t->art_text_x;
    st.flags = UI_ROW_TWO_LINE | UI_ROW_SEP;
    ui_list_set_style(&p->list, &st);
    p->list.get_sublabel = mix_sublabel;
    p->list.draw_thumb = mix_thumb;
    p->list.has_chevron = mix_chevron;
    return 0;
}

static void mix_leave(struct ui_screen *s)
{
    ui_screen_free(s);
}

static void mix_draw(struct ui_screen *s, unsigned dirty)
{
    struct mixes *p = s->priv;
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX], i, n;

    if (dirty & UI_DIRTY_BODY)
        ui_list_draw(&p->list, p->list.vp.y, p->list.vp.height);
    else if (dirty & UI_DIRTY_BAND)
        for (i = 0, n = ui_dirty_bands(y, h); i < n; i++)
            ui_list_draw(&p->list, y[i], h[i]);
}

static int mix_tick(struct ui_screen *s)
{
    struct mixes *p = s->priv;
    int wait = ui_list_tick(&p->list);

    if (wait == UI_TICK_ANIM)
        return wait;
    if ((p->gen != lib_generation() || p->seen != ui_smart_changes())
        && lib_state() == LIB_READY)
    {
        ui_list_set_count(&p->list, mix_read(p));
        ui_invalidate(UI_DIRTY_BODY);
    }
    if (!TIME_BEFORE(current_tick, p->next_art_poll))
    {
        p->next_art_poll = current_tick + HZ;
        if (ui_rowart_poll())
            ui_invalidate_band(p->list.vp.y, p->list.vp.height);
    }
    return wait;
}

static enum ui_result mix_input(struct ui_screen *s, const struct ui_input *in)
{
    struct mixes *p = s->priv;
    struct lib_mix m;
    int y[2], h[2], i, n;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        n = ui_list_move(&p->list, in->wheel_steps, y, h);
        for (i = 0; i < n; i++)
            ui_invalidate_band(y[i], h[i]);
        return UI_HANDLED;

    case UI_KEY_SELECT:
        if (!in->release || in->long_press)
            return UI_HANDLED;
        n = p->list.selected;
        if (n < p->own || n - p->own >= p->n)
        {
            ui_push(&ui_smart_screen,
                    n < p->own ? (void *)(intptr_t)(n + 1) : NULL);
            return UI_HANDLED;
        }
        m = p->mix[n - p->own];         /* playing allocates and yields */
        if (lib_mix_play(&m) == 0)
            ui_show_wps();
        return UI_HANDLED;

    default:
        return UI_IGNORED;
    }
}

const struct ui_screen_ops ui_mixes_screen = {
    .name    = "mixes",
    .enter   = mix_enter,
    .leave   = mix_leave,
    .draw    = mix_draw,
    .input   = mix_input,
    .timeout = NULL,
    .tick    = mix_tick,
};
