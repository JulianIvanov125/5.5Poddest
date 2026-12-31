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
/* Listening History: a year's (or all years') plays and hours, and the
 * lists of its songs, artists and albums heard most (lib_history()). The
 * centre button on a song plays the list from it, on an artist or album
 * opens that. The idea is RockWheel's.
 *
 * State: the screen arena (screen_stack.h). */
#include "config.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "file.h"
#include "lcd.h"
#include "lang.h"
#include "rbpaths.h"
#include "settings.h"
#include "timefuncs.h"
#include "ipodui/ipodui.h"
#include "ipodui/theme.h"
#include "ipodui/anim.h"
#include "ipodui/list.h"
#include "ipodui/paint.h"
#include "ipodui/library.h"
#include "ipodui/rowart.h"
#include "ipodui/safefile.h"
#include "ipodui/history.h"
#include "ipodui/uilog.h"
#include "ipodui/fe_be.h"
#include "ipodui/screens/screens.h"

static void body(struct viewport *vp)
{
    memset(vp, 0, sizeof(*vp));
    vp->y = ui_theme->header_h;
    vp->width = LCD_WIDTH;
    vp->height = LCD_HEIGHT - ui_theme->header_h;
}

static void draw_list(struct ui_list *l, unsigned dirty)
{
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX], i, n;

    if (dirty & UI_DIRTY_BODY)
        ui_list_draw(l, l->vp.y, l->vp.height);
    else if (dirty & UI_DIRTY_BAND)
        for (i = 0, n = ui_dirty_bands(y, h); i < n; i++)
            ui_list_draw(l, y[i], h[i]);
}

static void wheel(struct ui_list *l, int steps)
{
    int y[2], h[2], i, n = ui_list_move(l, steps, y, h);

    for (i = 0; i < n; i++)
        ui_invalidate_band(y[i], h[i]);
}

/* -- A list of what was heard most ---------------------------------------- */

struct top {
    struct ui_list list;
    struct lib_played row[LIB_PLAYED_MAX];
    int kind, n, gen;
    long next_art_poll;
};
_Static_assert(sizeof(struct top) <= UI_ARENA_B_HISTORY, "history: arena");

static int year;                        /* the one shown; 0: all */
static const short kind_lang[] = {
    LANG_IPODUI_HISTORY_SONGS, LANG_IPODUI_HISTORY_ARTISTS,
    LANG_IPODUI_HISTORY_ALBUMS,
};

static const char *top_label(int i, void *data, char *buf, size_t len)
{
    const struct top *p = data;

    if (p->n == 0)
        return str(LANG_IPODUI_HISTORY_NONE);
    return lib_played_label(p->row[i].idx, p->kind, buf, len);
}

static const char *top_sublabel(int i, void *data, char *buf, size_t len)
{
    const struct top *p = data;
    char a[64], n[32];

    if (p->n == 0)
        return NULL;
    snprintf(n, sizeof(n), str(LANG_IPODUI_HISTORY_N), p->row[i].plays);
    if (p->kind == LIB_PLAYED_ARTISTS)
        strlcpy(buf, n, len);
    else
        snprintf(buf, len, "%s - %s", n,
                 lib_played_label(p->row[i].idx, LIB_PLAYED_ARTISTS, a,
                                  sizeof(a)));
    return buf;
}

static bool top_thumb(int i, void *data, int size, bool fetch)
{
    const struct top *p = data;

    return ui_rowart_draw(p->n ? lib_track_art_key(p->row[i].idx) : 0,
                          UI_GLYPH_NOTE, 0, 0, size, fetch);
}

static bool top_chevron(int i, void *data)
{
    const struct top *p = data;

    (void)i;
    return p->n > 0 && p->kind != LIB_PLAYED_SONGS;
}

static void top_read(struct top *p)
{
    struct lib_played_total t;

    p->gen = lib_generation();
    p->n = MAX(lib_history(year, p->kind, p->row, LIB_PLAYED_MAX, &t), 0);
}

static int top_enter(struct ui_screen *s, const void *arg)
{
    const struct ui_theme *t = ui_theme;
    struct top *p = ui_screen_alloc(s, sizeof(*p));
    struct viewport vp;
    struct ui_row_style st;

    if (!p)
        return -1;
    p->kind = (int)(intptr_t)arg - 1;
    s->title = str(kind_lang[p->kind]);
    top_read(p);
    body(&vp);
    ui_list_init(&p->list, &vp, MAX(p->n, 1), top_label, p);
    memset(&st, 0, sizeof(st));
    st.rows = t->list_rows_art;
    st.thumb = t->art_box;
    st.text_x = t->art_text_x;
    st.flags = UI_ROW_TWO_LINE | UI_ROW_SEP;
    ui_list_set_style(&p->list, &st);
    p->list.get_sublabel = top_sublabel;
    p->list.draw_thumb = top_thumb;
    p->list.has_chevron = top_chevron;
    return 0;
}

static void any_leave(struct ui_screen *s)
{
    ui_screen_free(s);
}

static void top_draw(struct ui_screen *s, unsigned dirty)
{
    draw_list(&((struct top *)s->priv)->list, dirty);
}

static int top_tick(struct ui_screen *s)
{
    struct top *p = s->priv;
    int wait = ui_list_tick(&p->list);

    if (wait == UI_TICK_ANIM)
        return wait;
    if (p->gen != lib_generation() && lib_state() == LIB_READY)
    {
        top_read(p);
        ui_list_set_count(&p->list, MAX(p->n, 1));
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

static enum ui_result top_input(struct ui_screen *s,
                                const struct ui_input *in)
{
    struct top *p = s->priv;
    int i = p->list.selected;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        wheel(&p->list, in->wheel_steps);
        return UI_HANDLED;
    case UI_KEY_SELECT:
        if (!in->release || in->long_press || p->n == 0
            || p->gen != lib_generation())
            return UI_HANDLED;
        if (p->kind == LIB_PLAYED_SONGS)
        {
            struct lib_played row[LIB_PLAYED_MAX];  /* playing yields */

            memcpy(row, p->row, sizeof(row));
            if (lib_played_play(row, p->n, i) == 0)
                ui_show_wps();
        }
        else
        {
            struct ui_browse_arg b;
            char title[64];

            memset(&b, 0, sizeof(b));
            b.f = (struct lib_filter)LIB_FILTER_ANY;
            b.title = lib_played_label(p->row[i].idx, p->kind, title,
                                       sizeof(title));
            if (p->kind == LIB_PLAYED_ARTISTS)
            {
                b.cat = LIB_ALBUMS;
                b.f.artist = p->row[i].idx;
                b.all = UI_ALL_SONGS;
            }
            else
            {
                b.cat = LIB_SONGS;
                b.f.album = p->row[i].idx;
            }
            ui_push(&ui_browse_screen, &b);
        }
        return UI_HANDLED;
    default:
        return UI_IGNORED;
    }
}

static const struct ui_screen_ops top_screen = {
    .name = "history-top", .enter = top_enter, .leave = any_leave,
    .draw = top_draw, .input = top_input, .tick = top_tick,
};

/* -- The page ------------------------------------------------------------- */

enum { H_YEAR, H_SONGS, H_ARTISTS, H_ALBUMS, H_PLAYED, H_TIME, H_LASTFM,
       H_N };

struct page {
    struct ui_list list;
    struct lib_played_total tot;
};
_Static_assert(sizeof(struct page) <= UI_ARENA_B_HISTORY, "history: arena");

static const char *page_label(int row, void *data, char *buf, size_t len)
{
    const struct page *p = data;
    char v[48];
    int name;

    switch (row)
    {
    case H_YEAR:
        name = LANG_IPODUI_HISTORY_YEAR;
        if (year)
            snprintf(v, sizeof(v), "%d", year);
        else
            strlcpy(v, str(LANG_IPODUI_HISTORY_ALL), sizeof(v));
        break;
    case H_PLAYED:
        name = LANG_IPODUI_HISTORY_PLAYED;
        snprintf(v, sizeof(v), "%d", p->tot.plays);
        break;
    case H_TIME:
        name = LANG_IPODUI_HISTORY_TIME;
        snprintf(v, sizeof(v), str(LANG_IPODUI_HISTORY_HOURS),
                 (int)(p->tot.secs / 3600), (int)(p->tot.secs / 60 % 60));
        break;
    case H_LASTFM:
        name = LANG_IPODUI_LASTFM;
        strlcpy(v, str(global_settings.ipodui_lastfm ? LANG_ON : LANG_OFF),
                sizeof(v));
        break;
    default:
        return str(kind_lang[row - H_SONGS]);
    }
    snprintf(buf, len, "%s%c%s", str(name), UI_VALUE_SEP, v);
    return buf;
}

static bool page_chevron(int row, void *data)
{
    (void)data;
    return row >= H_SONGS && row <= H_ALBUMS;
}

static void page_read(struct page *p)
{
    struct lib_played one;

    lib_history(year, LIB_PLAYED_SONGS, &one, 1, &p->tot);
}

static int this_year(void)
{
    struct tm *tm = get_time();

    return valid_time(tm) ? tm->tm_year + 1900 : HISTORY_FIRST;
}

static int page_enter(struct ui_screen *s, const void *arg)
{
    struct page *p = ui_screen_alloc(s, sizeof(*p));
    struct viewport vp;

    (void)arg;
    if (!p)
        return -1;
    s->title = str(LANG_IPODUI_HISTORY);
    ui_log_flush();                     /* the songs heard since (uilog.c) */
    year = this_year();
    page_read(p);
    body(&vp);
    ui_list_init(&p->list, &vp, H_N, page_label, p);
    p->list.has_chevron = page_chevron;
    return 0;
}

static void page_draw(struct ui_screen *s, unsigned dirty)
{
    draw_list(&((struct page *)s->priv)->list, dirty);
}

static int page_tick(struct ui_screen *s)
{
    return ui_list_tick(&((struct page *)s->priv)->list);
}

static enum ui_result page_input(struct ui_screen *s,
                                 const struct ui_input *in)
{
    struct page *p = s->priv;
    int row = p->list.selected;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        wheel(&p->list, in->wheel_steps);
        return UI_HANDLED;
    case UI_KEY_SELECT:
        if (!in->release || in->long_press)
            return UI_HANDLED;
        if (row == H_YEAR)
        {
            /* this year, the ones before with a file, all, this year */
            year = year ? history_year_before(year) : this_year();
            page_read(p);
            ui_invalidate(UI_DIRTY_BODY);
        }
        else if (row == H_LASTFM)
        {
            global_settings.ipodui_lastfm = !global_settings.ipodui_lastfm;
            fe_settings_save();
            ui_invalidate(UI_DIRTY_BODY);
        }
        else if (page_chevron(row, NULL))
            ui_push(&top_screen, (void *)(intptr_t)(row - H_SONGS + 1));
        return UI_HANDLED;
    default:
        return UI_IGNORED;
    }
}

const struct ui_screen_ops ui_history_screen = {
    .name = "history", .enter = page_enter, .leave = any_leave,
    .draw = page_draw, .input = page_input, .tick = page_tick,
};
