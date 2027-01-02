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
 * iPod UI shell: podcast episodes deleted on the player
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
/* From the hold menu: of an episode copied by hand, Delete Episode; of a
 * show that has such episodes heard to their end, Delete Played Episodes.
 * Those Finder put there are its own (it would copy them again, and its
 * database lists them): they have no such item, nor has the one loaded now.
 *
 * One question, Cancel first. The files go, the rows with them (library.h
 * lib_hide()), and the library's check, the one that follows a computer's
 * visit, takes them out of the database. The idea is RockWheel's.
 *
 * State: the screen arena (UI_ARENA_B_PLNAME). */
#include "config.h"
#include <stdio.h>
#include <string.h>
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "file.h"
#include "lang.h"
#include "tagcache.h"
#include "ipodui/ipodui.h"
#include "ipodui/anim.h"
#include "ipodui/library.h"
#include "ipodui/uilog.h"
#include "ipodui/screens/screens.h"
#include "ipodui/screens/setwidgets.h"

enum { SEG_DELETE, SEG_CANCEL, SEG_N };
static const short seg_lang[SEG_N] = { LANG_DELETE, LANG_CANCEL_0 };

struct epdel {
    int  view;                  /* the episodes; the list's own, or opened */
    int  first, end;            /* its rows that are meant */
    int  gen;
    int  seg;
    bool played;
    char title[64];
};
_Static_assert(sizeof(struct epdel) <= UI_ARENA_B_PLNAME,
               "delete episode: arena bound");

static struct { int view, idx; bool played; } asked;
static char path[MAX_PATH];

static int show_open(int view, int idx)
{
    struct lib_filter f = LIB_FILTER_ANY;

    f.album = lib_id(view, idx);
    return f.album == LIB_ANY ? -1 : lib_open(LIB_PODCASTS, &f);
}

/* How many of the rows could go, as many as 'max' */
static int count(int view, int first, int end, bool played, int max)
{
    int i, n = 0;

    for (i = first; i < end && n < max; i++)
        n += lib_deletable(view, i, played, path, sizeof(path));
    return n;
}

int ui_ep_deletable(int view, int idx, bool played)
{
    int h, n;

    if (!played)
        return count(view, idx, idx + 1, false, 1);
    h = show_open(view, idx);
    n = h > 0 ? count(h, 0, lib_count(h), true, 1) : 0;
    if (h > 0)
        lib_close(h);
    return n;
}

static int ed_enter(struct ui_screen *s, const void *arg)
{
    struct epdel *p = ui_screen_alloc(s, sizeof(struct epdel));
    int n;

    (void)arg;
    if (!p)
        return -1;
    p->played = asked.played;
    p->seg = SEG_CANCEL;
    p->view = asked.played ? show_open(asked.view, asked.idx) : asked.view;
    p->first = asked.played ? 0 : asked.idx;
    p->end = asked.played ? (p->view > 0 ? lib_count(p->view) : 0)
                          : asked.idx + 1;
    p->gen = lib_generation();
    if (!p->played)
        lib_label(p->view, p->first, p->title, sizeof(p->title));
    else
    {
        n = count(p->view, p->first, p->end, true, LIB_HIDDEN_MAX);
        if (n == 1)
            strlcpy(p->title, str(LANG_IPODUI_ONE_EPISODE), sizeof(p->title));
        else
            snprintf(p->title, sizeof(p->title), str(LANG_IPODUI_N_EPISODES),
                     n);
    }
    s->title = p->title;
    return 0;
}

static void ed_leave(struct ui_screen *s)
{
    struct epdel *p = s->priv;

    if (p && p->played && p->view > 0)
        lib_close(p->view);
    ui_screen_free(s);
}

static void ed_draw(struct ui_screen *s, unsigned dirty)
{
    const struct epdel *p = s->priv;

    if (dirty & UI_DIRTY_BODY)
        ui_prompt_draw(p->played ? LANG_IPODUI_DELETE_PLAYED_ASK
                                 : LANG_IPODUI_DELETE_EP_ASK,
                       LANG_IPODUI_DELETE_EP_BODY);
    if (dirty & (UI_DIRTY_BODY | UI_DIRTY_BAND))
        ui_seg_draw(seg_lang, SEG_N, p->seg, (dirty & UI_DIRTY_BODY) != 0);
}

/* Nothing goes if the library changed under the question: the rows are of
 * the one that was asked about. */
static void delete_files(const struct epdel *p)
{
    static int gone[LIB_HIDDEN_MAX];
    int i, n = 0, failed = 0;

    for (i = p->first; i < p->end && n < LIB_HIDDEN_MAX
                       && p->gen == lib_generation(); i++)
    {
        int id = lib_id(p->view, i);

        if (!lib_deletable(p->view, i, p->played, path, sizeof(path)))
            continue;
        if (remove(path) == 0)
            gone[n++] = id;
        else
            failed++;
        yield();
    }
    for (i = 0; i < n; i++)
        lib_hide(gone[i]);
    if (n > 0)
        tagcache_start_scan();
    ui_log("lib", "episodes deleted n=%d failed=%d", n, failed);
    UPDATE_TRACE("episodes deleted n=%d failed=%d", n, failed);
}

static enum ui_result ed_input(struct ui_screen *s, const struct ui_input *in)
{
    struct epdel *p = s->priv;
    bool click = in->release && !in->long_press;
    int v = p->seg;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        v += in->wheel_steps;
        break;
    case UI_KEY_NEXT:
    case UI_KEY_PREV:
        v += !click ? 0 : in->key == UI_KEY_NEXT ? 1 : -1;
        break;
    case UI_KEY_SELECT:
        if (!click)
            return UI_HANDLED;
        if (v == SEG_DELETE)
            delete_files(p);
        return UI_POP;
    default:
        return UI_IGNORED;              /* MENU: Cancel */
    }
    v = MIN(MAX(v, 0), SEG_N - 1);
    if (v != p->seg)
    {
        p->seg = v;
        ui_invalidate_band(UI_SEG_Y, UI_SEG_H);
    }
    return UI_HANDLED;
}

static const struct ui_screen_ops epdelete_screen = {
    .name    = "episode-delete",
    .enter   = ed_enter,
    .leave   = ed_leave,
    .draw    = ed_draw,
    .input   = ed_input,
    .timeout = NULL,
    .tick    = NULL,
};

void ui_ep_delete_open(int view, int idx, bool played)
{
    asked.view = view;
    asked.idx = idx;
    asked.played = played;
    ui_push(&epdelete_screen, NULL);
}
