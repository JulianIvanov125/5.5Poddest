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
/* Smart Mixes: songs with something in common (library.h lib_mixes()), a
 * page each: the covers of nine of its albums, its name and its number of
 * songs. The wheel goes through them, the centre button plays one shuffled,
 * held it has a menu: its songs, and hiding it. The user's own smart playlists (smart.c) are
 * first; the last page makes one.
 * The idea and the kinds are RockWheel's.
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
#include "rbpaths.h"
#include "lcd.h"
#include "viewport.h"
#include "lang.h"
#include "ipodui/ipodui.h"
#include "ipodui/theme.h"
#include "ipodui/anim.h"
#include "ipodui/list.h"
#include "ipodui/paint.h"
#include "ipodui/library.h"
#include "ipodui/rowart.h"
#include "ipodui/safefile.h"
#include "ipodui/screens/holdmenu.h"
#include "ipodui/screens/screens.h"

struct mixes {
    struct lib_mix mix[LIB_MIX_MAX];
    int  at, rows;
    int  n, gen;                /* lib_generation() of them */
    int  seen;                  /* ui_smart_changes(), hidden_changes */
    int  own;                   /* the user's smart playlists: rows 0.. */
    struct { int songs, rep; } mine[UI_SMART_MAX];
    int  cover[LIB_COVERS_MAX], covers;
    int  cover_of;              /* the row they are of, or -1 */
    bool owed;                  /* some not read yet: the wheel turned */
    long turned;                /* when it did */
    long next_art_poll;         /* tick of the next art builder check */
};

_Static_assert(sizeof(struct mixes) <= UI_ARENA_B_MIXES, "mixes: arena");

/* -- Hidden mixes ---------------------------------------------------------- */

/* A mix is known by its kind, and its genre's name or its decade: what it
 * has in it may change. Kept in a file, newest last; the oldest is shown
 * again past HIDDEN_MAX. */
#define HIDDEN_FILE  ROCKBOX_DIR "/hidden_mixes.dat"
#define HIDDEN_TMP   ROCKBOX_DIR "/hidden_mixes.tmp"
#define HIDDEN_OLD   ROCKBOX_DIR "/hidden_mixes.old"
#define HIDDEN_MAGIC 0x31484d50u        /* "PMH1" */
#define HIDDEN_MAX   32

static uint32_t hidden[HIDDEN_MAX];
static int hiddens = -1;                /* -1: not read yet */
static int hidden_changes;

static uint32_t mix_key(const struct lib_mix *m)
{
    char genre[LIB_CACHE_LEN];
    const char *g;
    uint32_t k = m->kind == LIB_MIX_DECADE ? m->value : 0;

    if (m->kind == LIB_MIX_GENRE)
        for (g = lib_mix_genre(m, genre, sizeof(genre)); *g; g++)
            k = (k ^ (unsigned char)*g) * 16777619u;
    return (uint32_t)m->kind << 24 | ((k ^ k >> 24) & 0xffffff);
}

static void hidden_read(void)
{
    uint32_t magic = 0;
    ssize_t got;
    int fd;

    if (hiddens >= 0)
        return;
    hiddens = 0;
    safefile_recover(HIDDEN_FILE, HIDDEN_TMP, HIDDEN_OLD);
    fd = open(HIDDEN_FILE, O_RDONLY);
    if (fd < 0)
        return;
    if (read(fd, &magic, sizeof(magic)) == sizeof(magic)
        && magic == HIDDEN_MAGIC
        && (got = read(fd, hidden, sizeof(hidden))) > 0)
        hiddens = got / sizeof(hidden[0]);
    close(fd);
}

static void hidden_save(void)
{
    uint32_t magic = HIDDEN_MAGIC;
    ssize_t size = hiddens * sizeof(hidden[0]);
    int fd = open(HIDDEN_TMP, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    bool ok;

    hidden_changes++;
    if (fd < 0)
        return;
    ok = write(fd, &magic, sizeof(magic)) == sizeof(magic)
         && write(fd, hidden, size) == size && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    if (!ok || safefile_replace(HIDDEN_TMP, HIDDEN_FILE, HIDDEN_OLD) < 0)
        safefile_remove(HIDDEN_TMP, HIDDEN_FILE);
    UPDATE_TRACE("mixes hidden n=%d ok=%d", hiddens, ok);
}

int ui_mixes_shown(struct lib_mix *m)
{
    int i, k, out = 0, n = lib_mixes(m);

    hidden_read();
    for (i = 0; i < n && hiddens > 0; i++)
    {
        uint32_t key = mix_key(&m[i]);

        for (k = 0; k < hiddens && hidden[k] != key; k++)
            ;
        if (k == hiddens)
            m[out++] = m[i];
    }
    return hiddens > 0 ? out : n;
}

static const char *mix_label(const struct mixes *p, int row, char *buf, size_t len)
{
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

static const char *mix_sublabel(const struct mixes *p, int row, char *buf, size_t len)
{
    if (row - p->own >= p->n)
        return NULL;
    snprintf(buf, len, str(LANG_IPODUI_N_SONGS),
             row < p->own ? p->mine[row].songs : p->mix[row - p->own].songs);
    return buf;
}

static void mix_read(struct mixes *p)
{
    int i;

    p->gen = lib_generation();
    p->n = ui_mixes_shown(p->mix);
    p->own = ui_smart_count();
    p->seen = ui_smart_changes() + hidden_changes;
    for (i = 0; i < p->own; i++)
        p->mine[i].songs = lib_smart_count(ui_smart_get(i), &p->mine[i].rep);
    p->cover_of = -1;
    p->rows = p->own + p->n + 1;
    p->at = MIN(p->at, p->rows - 1);
}

/* Not the header */
static void page_dirty(void)
{
    ui_invalidate_band(ui_theme->header_h, LCD_HEIGHT - ui_theme->header_h);
}

/* -- a page ---------------------------------------------------------------- */

#define GAP         2
#define ART_Y       5                   /* from the header down */
#define NAME_Y      197
#define COUNT_Y     215
#define DOTS_Y      235
#define REST_TICKS  (HZ / 6)            /* no reads while the wheel turns */

static void centred(struct viewport *vp, int y, int font, unsigned fg,
                    const char *s)
{
    int w, h;

    vp->y = y;
    vp->height = MIN(22, LCD_HEIGHT - y);
    vp->font = font;
    vp->fg_pattern = fg;
    lcd_set_viewport(vp);
    lcd_getstringsize(s, &w, &h);
    lcd_putsxy(MAX(0, (vp->width - w) / 2), 0, s);
}

/* More that way */
static void arrow(int x, int dir)
{
    int i, y = ui_theme->header_h + ART_Y + (3 * ui_theme->art_box) / 2;

    for (i = -9; i <= 9; i++)
    {
        int at = x - dir * (i < 0 ? -i : i);

        lcd_hline(MIN(at, at - 2 * dir), MAX(at, at - 2 * dir), y + i);
    }
}

static void draw_covers(struct mixes *p, int top)
{
    const int box = ui_theme->art_box;
    bool fetch = TIME_AFTER(current_tick, p->turned + REST_TICKS);
    int i, side, x0, y0;

    if (p->cover_of != p->at)
    {
        p->covers = p->at < p->own
            ? lib_smart_covers(ui_smart_get(p->at), p->cover, LIB_COVERS_MAX)
            : lib_mix_covers(&p->mix[p->at - p->own], p->cover,
                             LIB_COVERS_MAX);
        p->cover_of = p->at;
    }
    side = p->covers >= 9 ? 3 : p->covers >= 4 ? 2 : 1;
    x0 = (LCD_WIDTH - side * (box + GAP) + GAP) / 2;
    y0 = top + ((3 - side) * (box + GAP)) / 2;
    p->owed = false;
    for (i = 0; i < side * side; i++)
    {
        /* the song played most in the middle */
        int k = side == 3 ? (i == 4 ? 0 : i == 0 ? 4 : i) : i;

        if (!ui_rowart_draw(k < p->covers
                            ? lib_track_art_key(p->cover[k]) : 0,
                            UI_GLYPH_NOTE, x0 + i % side * (box + GAP),
                            y0 + i / side * (box + GAP), box, fetch))
            p->owed = true;
    }
}

/* The last page: a plus */
static void draw_new(int top)
{
    const int box = 3 * ui_theme->art_box + 2 * GAP;
    int x = (LCD_WIDTH - box) / 2, c = box / 2, i;

    for (i = 0; i < box; i++)
    {
        lcd_set_foreground(ui_paint_selection_row(i, box));
        lcd_hline(x, x + box - 1, top + i);
    }
    lcd_set_foreground(LCD_WHITE);
    lcd_fillrect(x + c - 36, top + c - 5, 73, 11);
    lcd_fillrect(x + c - 5, top + c - 36, 11, 73);
}

static void mix_draw(struct ui_screen *s, unsigned dirty)
{
    const struct ui_theme *t = ui_theme;
    struct mixes *p = s->priv;
    char buf[LIB_CACHE_LEN + 24];
    const char *sub;
    struct viewport vp;
    int i, x;

    if (!(dirty & (UI_DIRTY_BODY | UI_DIRTY_BAND)))
        return;
    lcd_set_viewport(NULL);
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_set_foreground(t->list_bg);
    lcd_fillrect(0, t->header_h, LCD_WIDTH, LCD_HEIGHT - t->header_h);
    lcd_set_foreground(t->list_fg_sub);
    if (p->at > 0)
        arrow(24, -1);
    if (p->at < p->rows - 1)
        arrow(LCD_WIDTH - 25, 1);
    if (p->at < p->rows - 1)
        draw_covers(p, t->header_h + ART_Y);
    else
    {
        p->owed = false;
        draw_new(t->header_h + ART_Y);
    }
    x = (LCD_WIDTH - 10 * p->rows + 6) / 2;
    for (i = 0; i < p->rows; i++)
    {
        lcd_set_foreground(i == p->at ? t->value_fg : t->list_sep);
        lcd_fillrect(x + 10 * i, DOTS_Y, 4, 4);
    }
    memset(&vp, 0, sizeof(vp));
    viewport_set_fullscreen(&vp, SCREEN_MAIN);
    vp.x = 6;
    vp.width = LCD_WIDTH - 12;
    vp.drawmode = DRMODE_FG;
    centred(&vp, NAME_Y, t->font_ui, t->list_fg,
            mix_label(p, p->at, buf, sizeof(buf)));
    sub = mix_sublabel(p, p->at, buf, sizeof(buf));
    if (sub)
        centred(&vp, COUNT_Y, t->font_small, t->list_fg_sub, sub);
    lcd_set_viewport(NULL);
}

static int mix_enter(struct ui_screen *s, const void *arg)
{
    struct mixes *p = ui_screen_alloc(s, sizeof(struct mixes));

    if (!p)
        return -1;
    s->title = arg ? arg : str(LANG_IPODUI_SMART_MIXES);
    p->turned = current_tick - HZ;
    mix_read(p);
    return 0;
}

static void mix_leave(struct ui_screen *s)
{
    ui_screen_free(s);
}

static int mix_tick(struct ui_screen *s)
{
    struct mixes *p = s->priv;

    if ((p->gen != lib_generation() || p->seen != ui_smart_changes() + hidden_changes)
        && lib_state() == LIB_READY)
    {
        mix_read(p);
        page_dirty();
        return 1;
    }
    if (p->owed)
    {
        long left = p->turned + REST_TICKS + 1 - current_tick;

        if (left > 0)
            return left;
        p->owed = false;
        page_dirty();
        return 1;
    }
    if (!TIME_BEFORE(current_tick, p->next_art_poll))
    {
        p->next_art_poll = current_tick + HZ;
        if (ui_rowart_poll())
            page_dirty();
    }
    return HZ;
}

static struct lib_mix songs_of;         /* what the pushed screen lists: a mix */
static int songs_own;                   /* ... or the playlist before it, 0: none */
static char songs_title[LIB_CACHE_LEN + 24];

void ui_mix_songs_open(void)
{
    ui_push(&ui_mixsongs_screen, NULL);
}

void ui_mix_hide(bool hide)
{
    if (!hide)
        hiddens = 0;
    else
    {
        if (hiddens == HIDDEN_MAX)
            memmove(hidden, hidden + 1, --hiddens * sizeof(hidden[0]));
        hidden[hiddens++] = mix_key(&songs_of);
    }
    hidden_save();
}

/* The menu of page n */
static void mix_menu(struct mixes *p, int n)
{
    struct ui_hold_arg a;
    char name[LIB_CACHE_LEN + 24];
    bool songs = n < p->own + p->n;

    memset(&a, 0, sizeof(a));
    a.ctx = UI_HOLD_A_MIX;
    a.view = a.idx = -1;
    a.otg_pos = (songs ? UI_MIX_SONGS : 0)
                | (songs && n >= p->own ? UI_MIX_HIDE : 0)
                | (hiddens > 0 ? UI_MIX_RESTORE : 0);
    if (!a.otg_pos)
        return;
    songs_own = n < p->own ? n + 1 : 0;
    if (songs)
    {
        if (!songs_own)
            songs_of = p->mix[n - p->own];
        strlcpy(songs_title, mix_label(p, n, name, sizeof(name)),
                sizeof(songs_title));
    }
    ui_hold_push(&a);
}

static enum ui_result mix_input(struct ui_screen *s, const struct ui_input *in)
{
    struct mixes *p = s->priv;
    struct lib_mix m;
    int n = p->at;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        n = MIN(MAX(n + in->wheel_steps, 0), p->rows - 1);
        if (n != p->at)
        {
            p->at = n;
            p->turned = current_tick;
            page_dirty();
        }
        return UI_HANDLED;

    case UI_KEY_SELECT:
        if (in->long_press && !in->release && p->gen == lib_generation())
        {
            mix_menu(p, n);
            return UI_HANDLED;
        }
        if (!in->release || in->long_press)
            return UI_HANDLED;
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

/* -- a mix's songs --------------------------------------------------------- */

struct mixsongs {
    struct ui_list list;
    int view, gen;
};

_Static_assert(sizeof(struct mixsongs) <= UI_ARENA_B_MIXSONGS,
               "mixsongs: arena");

static const char *ms_label(int row, void *data, char *buf, size_t len)
{
    return lib_label(((struct mixsongs *)data)->view, row, buf, len);
}

static const char *ms_sublabel(int row, void *data, char *buf, size_t len)
{
    return lib_sublabel(((struct mixsongs *)data)->view, row, buf, len);
}

static int ms_unplayable(int row, void *data)
{
    return lib_row_unplayable(((struct mixsongs *)data)->view, row);
}

static int ms_enter(struct ui_screen *s, const void *arg)
{
    const struct ui_theme *t = ui_theme;
    struct mixsongs *p = ui_screen_alloc(s, sizeof(struct mixsongs));
    struct ui_row_style st;
    struct viewport vp;

    (void)arg;
    if (!p)
        return -1;
    p->gen = lib_generation();
    p->view = songs_own ? lib_smart_open(ui_smart_get(songs_own - 1))
                        : lib_mix_open(&songs_of);
    if (p->view <= 0)
    {
        ui_screen_free(s);
        return -1;
    }
    s->title = songs_title;
    memset(&vp, 0, sizeof(vp));
    vp.y = t->header_h;
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT - t->header_h;
    ui_list_init(&p->list, &vp, lib_count(p->view), ms_label, p);
    memset(&st, 0, sizeof(st));
    st.rows = t->list_rows_two;
    st.text_x = t->text_pad_x;
    st.flags = UI_ROW_TWO_LINE | UI_ROW_SEP;
    ui_list_set_style(&p->list, &st);
    p->list.get_sublabel = ms_sublabel;
    p->list.unplayable = ms_unplayable;
    return 0;
}

static void ms_leave(struct ui_screen *s)
{
    lib_close(((struct mixsongs *)s->priv)->view);
    ui_screen_free(s);
}

static void ms_draw(struct ui_screen *s, unsigned dirty)
{
    struct mixsongs *p = s->priv;
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX], i, n;

    if (dirty & UI_DIRTY_BODY)
        ui_list_draw(&p->list, p->list.vp.y, p->list.vp.height);
    else if (dirty & UI_DIRTY_BAND)
        for (i = 0, n = ui_dirty_bands(y, h); i < n; i++)
            ui_list_draw(&p->list, y[i], h[i]);
}

static int ms_tick(struct ui_screen *s)
{
    struct mixsongs *p = s->priv;

    if (p->gen != lib_generation())
    {
        ui_pop_request(s);              /* another library: another mix */
        return 1;
    }
    return ui_list_tick(&p->list);
}

static enum ui_result ms_input(struct ui_screen *s, const struct ui_input *in)
{
    struct mixsongs *p = s->priv;
    struct ui_hold_arg a;
    int y[2], h[2], i, n;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        n = ui_list_move(&p->list, in->wheel_steps, y, h);
        for (i = 0; i < n; i++)
            ui_invalidate_band(y[i], h[i]);
        return UI_HANDLED;

    case UI_KEY_SELECT:
        if (p->gen != lib_generation())
            return UI_HANDLED;
        i = p->list.selected;
        if (in->release && !in->long_press)
        {
            if (!ui_noplay_row(p->view, i) && lib_play(p->view, i, false) == 0)
                ui_show_wps();
        }
        else if (in->long_press && !in->release)
        {
            n = lib_id(p->view, i);
            memset(&a, 0, sizeof(a));
            a.ctx = UI_HOLD_SONG;
            a.view = p->view;
            a.idx = i;
            a.tc_idx = n >= 0 ? n + 1 : 0;
            a.db_gen = ui_hold_db_gen();
            ui_hold_push(&a);
        }
        return UI_HANDLED;

    default:
        return UI_IGNORED;
    }
}

const struct ui_screen_ops ui_mixsongs_screen = {
    .name    = "mixsongs",
    .enter   = ms_enter,
    .leave   = ms_leave,
    .draw    = ms_draw,
    .input   = ms_input,
    .timeout = NULL,
    .tick    = ms_tick,
};
