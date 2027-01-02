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
 * iPod UI shell: Up Next, and Play Next / Play Last of the hold menu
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
/* The songs that follow the one that plays, with their covers; the centre
 * button goes to one. And what puts songs there: a row of the library goes
 * after the song that plays, or at the end of the queue. The idea is
 * RockWheel's.
 *
 * A queue made elsewhere knows its songs by their number in the library
 * (dbqueue.h); the ones put in here, and those of Shuffle Songs, by file
 * name, which is looked up once per song in view, at rest.
 *
 * State: the screen arena (screen_stack.h); the rows are a LIB_OTG view. */
#include "config.h"
#include <stdio.h>
#include <string.h>
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "lang.h"
#include "audio.h"
#include "playlist.h"
#include "tagcache.h"
#include "ipodui/ipodui.h"
#include "ipodui/theme.h"
#include "ipodui/anim.h"
#include "ipodui/list.h"
#include "ipodui/library.h"
#include "ipodui/lib_shuffle.h"
#include "ipodui/dbqueue.h"
#include "ipodui/rowart.h"
#include "ipodui/screens/screens.h"
#include "ipodui/screens/holdmenu.h"

#define UPN_MAX     100         /* songs shown */

struct upnext {
    struct ui_list list;
    int  view, n;               /* LIB_OTG view of the rows, <= 0: none */
    int  gen, index, amount;    /* the library and the queue it shows */
    unsigned char seen[(UPN_MAX + 7) / 8];      /* looked up */
    long next_art_poll;
};
_Static_assert(sizeof(struct upnext) <= UI_ARENA_B_UPNEXT, "up next: arena");

bool ui_queue_can_add(void)
{
    return (audio_status() & AUDIO_STATUS_PLAY) && playlist_amount() > 0
           && !lib_queue_is_book(playlist_get_current());
}

bool ui_queue_has_end(void)
{
    return !lib_shuffle_active();
}

/* The songs of view 'th' into the queue. Returns how many went in. */
static int add_rows(int th, bool next)
{
    int gen = tagcache_ui_generation(), i, n = lib_count(th), added = 0;
    int pos = next ? PLAYLIST_INSERT_FIRST : PLAYLIST_INSERT_LAST;
    int sh = lib_scratch_open();

    if (sh < 0)
        return -1;
    for (i = 0; i < n; i++)
    {
        int32_t *rows = lib_view_rows(th), flag, row;
        const char *path;

        if (!rows || gen != tagcache_ui_generation())
            break;
        row = rows[i];
        if (!tagcache_ui_seeks(row, &flag) || TAGCACHE_UI_UNPLAYABLE(flag))
            continue;
#ifdef HAVE_BCMFW_VIDEO
        if (flag & TAGCACHE_UI_VIDEO)
            continue;
#endif
        path = lib_scratch_path(sh, row);       /* yields */
        if (!path)
            continue;
        if (playlist_insert_track(NULL, path, pos, false, false) < 0)
            break;                              /* the queue is full */
        if (next)
            pos = PLAYLIST_INSERT;              /* after the one before */
        added++;
    }
    lib_scratch_close(sh);
    if (added)
    {
        playlist_sync(NULL);    /* what was buffered to follow is old */
        lib_shuffle_queue_grew();
    }
    return added;
}

int ui_queue_add(int view, int idx, bool next)
{
    int th, n;

    if (!ui_queue_can_add())
        return -1;
    th = lib_row_tracks(view, idx);
    if (th <= 0)
        return -1;
    n = add_rows(th, next);
    lib_close(th);
    UPDATE_TRACE("queue add %s n=%d amount=%d", next ? "next" : "last", n,
                 playlist_amount());
    return n > 0 ? 0 : -1;
}

/* -- the screen -- */

static int left_ahead(void)
{
    int n = playlist_amount() - playlist_get_display_index();

    return (audio_status() & AUDIO_STATUS_PLAY)
           ? MAX(0, MIN(n, UPN_MAX)) : 0;
}

static int queue_index(int row)
{
    return (playlist_get_current()->index + 1 + row) % playlist_amount();
}

/* Up Next as it was when the hold menu opened: a song that began since has
 * moved every row */
static int drop_index, drop_amount;

int ui_queue_drop(int row)
{
    int n = playlist_amount(), first = playlist_get_display_index(), rc = 0;

    if (drop_index != playlist_get_current()->index || drop_amount != n
        || lib_shuffle_active())
        return -1;
    if (row >= 0)
        rc = playlist_delete_range_ipodui(NULL, queue_index(row), 1) - 1;
    else
    {
        /* to the list's end, then the part that wrapped round to its start:
         * one flush below, not one for every song */
        playlist_delete_range_ipodui(NULL, -1, n - first);
        playlist_delete_range_ipodui(NULL, 0, playlist_amount() - first);
        rc = playlist_amount() > first ? -1 : 0;
    }
    playlist_sync(NULL);                /* what was buffered is old */
    UPDATE_TRACE("queue drop row=%d amount=%d rc=%d", row, playlist_amount(),
                 rc);
    return rc < 0 ? -1 : 0;
}

static int upn_read(struct upnext *p)
{
    int32_t *rows;
    int i;

    if (p->view > 0)
        lib_close(p->view);
    memset(p->seen, 0, sizeof(p->seen));
    p->gen = lib_generation();
    p->index = playlist_get_current()->index;
    p->amount = playlist_amount();
    p->n = left_ahead();
    p->view = p->n > 0 ? lib_otg_view_new(p->n, 0) : -1;
    rows = p->view > 0 ? lib_view_rows(p->view) : NULL;
    if (!rows)
        p->n = 0;
    for (i = 0; i < p->n; i++)
        rows[i] = LIB_OTG_UNRES;        /* no name until looked up */
    return p->n;
}

/* Looks one row in view up. True: there may be more. */
static bool upn_look(struct upnext *p)
{
    int i, y, h, end = MIN(p->n, p->list.top + ui_theme->list_rows_art + 1);

    if (ui_list_gliding(&p->list) || ui_anim_active()
        || lib_state() != LIB_READY)
        return false;
    for (i = MAX(p->list.top, 0); i < end; i++)
    {
        int32_t slot = -1, *rows;
        int id = -1, after;

        if (p->seen[i / 8] & (1 << (i % 8)))
            continue;
        p->seen[i / 8] |= 1 << (i % 8);
        after = playlist_ahead_ipodui(i + 1, &slot);
        if (after >= 0)
            id = slot >= 0 ? dbq_master(slot) : lib_shuffle_entry(after);
        if (id < 0)
        {
            struct playlist_track_info info;
            struct tagcache_search tcs;

            if (playlist_get_track_info(NULL, queue_index(i), &info) >= 0
                && tagcache_find_index(&tcs, info.filename))
            {
                id = tcs.idx_id;
                tagcache_search_finish(&tcs);
            }
        }
        rows = lib_view_rows(p->view);
        if (rows && id >= 0)
            rows[i] = id;
        if (i == p->list.selected)      /* its name may be a long one */
            ui_list_set_count(&p->list, p->n);
        if (ui_list_row_band(&p->list, i, &y, &h))
            ui_invalidate_band(y, h);
        return true;
    }
    return false;
}

static const char *upn_label(int row, void *data, char *buf, size_t len)
{
    const struct upnext *p = data;

    if (p->n <= 0)
        return str(LANG_IPODUI_UP_NEXT_NONE);
    /* before it is looked up the view must not be asked: it keeps what it
     * answered */
    return lib_id(p->view, row) < 0 ? "" : lib_label(p->view, row, buf, len);
}

static const char *upn_sublabel(int row, void *data, char *buf, size_t len)
{
    const struct upnext *p = data;

    return p->n > 0 && lib_id(p->view, row) >= 0
           ? lib_sublabel(p->view, row, buf, len) : NULL;
}

static bool upn_thumb(int row, void *data, int size, bool fetch)
{
    const struct upnext *p = data;
    int id = p->n > 0 ? lib_id(p->view, row) : -1;

    return ui_rowart_draw(id >= 0 ? lib_track_art_key(id) : 0, UI_GLYPH_NOTE,
                          0, 0, size, fetch);
}

static bool upn_chevron(int row, void *data)
{
    (void)row; (void)data;
    return false;
}

static int upn_enter(struct ui_screen *s, const void *arg)
{
    const struct ui_theme *t = ui_theme;
    struct upnext *p = ui_screen_alloc(s, sizeof(struct upnext));
    struct viewport vp;
    struct ui_row_style st;

    (void)arg;
    if (!p)
        return -1;
    s->title = str(LANG_IPODUI_UP_NEXT);
    memset(&vp, 0, sizeof(vp));
    vp.y = t->header_h;
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT - t->header_h;
    ui_list_init(&p->list, &vp, MAX(upn_read(p), 1), upn_label, p);
    memset(&st, 0, sizeof(st));
    st.rows = t->list_rows_art;
    st.thumb = t->art_box;
    st.text_x = t->art_text_x;
    st.flags = UI_ROW_TWO_LINE | UI_ROW_SEP;
    ui_list_set_style(&p->list, &st);
    p->list.get_sublabel = upn_sublabel;
    p->list.draw_thumb = upn_thumb;
    p->list.has_chevron = upn_chevron;
    UPDATE_TRACE("upnext open n=%d", p->n);
    return 0;
}

static void upn_leave(struct ui_screen *s)
{
    struct upnext *p = s->priv;

    if (p->view > 0)
        lib_close(p->view);
    ui_screen_free(s);
}

static void upn_draw(struct ui_screen *s, unsigned dirty)
{
    struct upnext *p = s->priv;
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX], i, n;

    if (dirty & UI_DIRTY_BODY)
        ui_list_draw(&p->list, p->list.vp.y, p->list.vp.height);
    else if (dirty & UI_DIRTY_BAND)
        for (i = 0, n = ui_dirty_bands(y, h); i < n; i++)
            ui_list_draw(&p->list, y[i], h[i]);
}

static int upn_tick(struct ui_screen *s)
{
    struct upnext *p = s->priv;
    int wait = ui_list_tick(&p->list);

    if (wait == UI_TICK_ANIM)
        return wait;
    if (p->index != playlist_get_current()->index
        || p->amount != playlist_amount() || p->gen != lib_generation())
    {   /* the next song began, or the queue grew */
        ui_list_set_count(&p->list, MAX(upn_read(p), 1));
        ui_invalidate(UI_DIRTY_BODY);
    }
    if (upn_look(p))
        return 1;
    if (!TIME_BEFORE(current_tick, p->next_art_poll))
    {
        p->next_art_poll = current_tick + HZ;
        if (ui_rowart_poll())
            ui_invalidate_band(p->list.vp.y, p->list.vp.height);
    }
    return MIN(wait, HZ / 2);
}

static enum ui_result upn_input(struct ui_screen *s, const struct ui_input *in)
{
    struct upnext *p = s->priv;
    int y[2], h[2], i, n;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        n = ui_list_move(&p->list, in->wheel_steps, y, h);
        for (i = 0; i < n; i++)
            ui_invalidate_band(y[i], h[i]);
        return UI_HANDLED;

    case UI_KEY_SELECT:
        if (in->long_press && !in->release && p->n > 0)
        {
            struct ui_hold_arg a;
            int id = lib_id(p->view, p->list.selected);

            memset(&a, 0, sizeof(a));
            a.ctx = UI_HOLD_QUEUE;
            a.view = p->view;
            a.idx = p->list.selected;
            a.tc_idx = id >= 0 ? id + 1 : 0;
            a.db_gen = ui_hold_db_gen();
            drop_index = p->index;
            drop_amount = p->amount;
            ui_hold_push(&a);
            return UI_HANDLED;
        }
        if (!in->release || in->long_press || p->n <= 0)
            return UI_HANDLED;
        /* the song changed since the list was read: not that row's song */
        if (p->index != playlist_get_current()->index
            || p->amount != playlist_amount())
            return UI_HANDLED;
        playlist_start(queue_index(p->list.selected), 0, 0);
        return UI_POP;                  /* Now Playing is under it */

    default:
        return UI_IGNORED;
    }
}

const struct ui_screen_ops ui_upnext_screen = {
    .name    = "upnext",
    .enter   = upn_enter,
    .leave   = upn_leave,
    .draw    = upn_draw,
    .input   = upn_input,
    .timeout = NULL,
    .tick    = upn_tick,
};
