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
#include "ipodui/header.h"            /* UI_HEADER_DARK */
#include "ipodui/usbscreen.h"         /* ui_dark_body() */
#include "ipodui/uilog.h"
#include "ipodui/fe_be.h"
#include "ipodui/screens/screens.h"
#include "ipodui/screens/setwidgets.h"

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

static struct lib_played top_row[LIB_PLAYED_MAX];       /* the one list's */

struct top {
    struct ui_list list;
    int kind, n, gen;
    long next_art_poll;
};
_Static_assert(sizeof(struct top) <= UI_ARENA_B_HISTORY, "history: arena");

static int year;                        /* the one shown; 0: all */
static const short kind_lang[] = {
    LANG_IPODUI_HISTORY_SONGS, LANG_IPODUI_HISTORY_ARTISTS,
    LANG_IPODUI_HISTORY_ALBUMS, LANG_IPODUI_HISTORY_GENRES,
    LANG_IPODUI_HISTORY_NEW, LANG_IPODUI_HISTORY_DECADES,
    LANG_IPODUI_HISTORY_MARKS,
};

static bool of_songs(int kind)
{
    return kind == LIB_PLAYED_SONGS || kind == LIB_PLAYED_NEW
           || kind == LIB_PLAYED_MARKS;
}

static const char *top_label(int i, void *data, char *buf, size_t len)
{
    const struct top *p = data;

    if (p->n == 0)
        return str(LANG_IPODUI_HISTORY_NONE);
    return lib_played_label(top_row[i].idx, p->kind, buf, len);
}

static const char *top_sublabel(int i, void *data, char *buf, size_t len)
{
    const struct top *p = data;
    char a[64], n[32];

    if (p->n == 0)
        return NULL;
    if (p->kind == LIB_PLAYED_MARKS)    /* the number, and the day */
    {
        time_t t = top_row[i].when;
        struct tm tm;

        gmtime_r(&t, &tm);
        snprintf(n, sizeof(n), "%d \xc2\xb7 %d.%02d.%d", top_row[i].plays,
                 tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900);
    }
    else
        snprintf(n, sizeof(n), str(LANG_IPODUI_HISTORY_N), top_row[i].plays);
    if (p->kind == LIB_PLAYED_ARTISTS || p->kind == LIB_PLAYED_GENRES)
        strlcpy(buf, n, len);
    else
        snprintf(buf, len, "%s - %s", n,
                 lib_played_label(top_row[i].idx, LIB_PLAYED_ARTISTS, a,
                                  sizeof(a)));
    return buf;
}

static bool top_thumb(int i, void *data, int size, bool fetch)
{
    const struct top *p = data;

    return ui_rowart_draw(p->n ? lib_track_art_key(top_row[i].idx) : 0,
                          UI_GLYPH_NOTE, 0, 0, size, fetch);
}

static bool top_chevron(int i, void *data)
{
    const struct top *p = data;

    (void)i;
    return p->n > 0 && !of_songs(p->kind);
}

static void top_read(struct top *p)
{
    struct lib_played_total t;

    p->gen = lib_generation();
    p->n = MAX(lib_history(year, p->kind, top_row, LIB_PLAYED_MAX, &t), 0);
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
        if (of_songs(p->kind))
        {
            struct lib_played row[LIB_PLAYED_MAX];  /* playing yields */

            memcpy(row, top_row, sizeof(row));
            if (lib_played_play(row, p->n, i) == 0)
                ui_show_wps();
        }
        else
        {
            struct ui_browse_arg b;
            char title[64];

            memset(&b, 0, sizeof(b));
            b.f = (struct lib_filter)LIB_FILTER_ANY;
            b.title = lib_played_label(top_row[i].idx, p->kind, title,
                                       sizeof(title));
            if (p->kind != LIB_PLAYED_ALBUMS)
            {
                b.cat = LIB_ALBUMS;
                if (p->kind == LIB_PLAYED_GENRES)
                    b.f.genre = top_row[i].idx;
                else
                    b.f.artist = top_row[i].idx;
                b.all = UI_ALL_SONGS;
            }
            else
            {
                b.cat = LIB_SONGS;
                b.f.album = top_row[i].idx;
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

/* -- Highlights: the year on one screen ----------------------------------- */

struct recap {
    struct lib_played_total tot;
    struct lib_played best[3];          /* by enum lib_played_kind */
    bool have[3];
    char title[40];
    int  at, years;                     /* the page, of how many */
    long next_art_poll;
};
_Static_assert(sizeof(struct recap) <= UI_ARENA_B_HISTORY, "history: arena");

#define RC_BIG      52                  /* baselines: the two numbers, */
#define RC_CAPTION  67                  /* ... their names */
#define RC_DOTS_Y   75
#define RC_ART_Y    98                  /* covers, their captions above */
#define RC_COL      (LCD_WIDTH / 3)
#define RC_BAR_BOT  222                 /* the hours' bars stand here */
#define RC_BAR_H    34
#define RC_BAR_X    16
#define RC_BAR_P    12                  /* an hour's width */

static void rc_text(struct viewport *vp, int font, unsigned fg, int cx,
                    int base, int w, const char *s)
{
    vp->font = font;
    vp->fg_pattern = fg;
    lcd_set_viewport(vp);
    ui_paint_text_centre(cx, base, w, s);
}

static void rc_bars(struct viewport *vp, const struct recap *p)
{
    int i, j, max = 1, top = 0;
    char b[40];

    for (i = 0; i < 24; i++)
        if (p->tot.hour[i] > max)
        {
            max = p->tot.hour[i];
            top = i;
        }
    snprintf(b, sizeof(b), str(LANG_IPODUI_RECAP_HOUR), top);
    rc_text(vp, ui_theme->font_small, LCD_RGBPACK(0xe2, 0xe6, 0xec),
            LCD_WIDTH / 2, RC_BAR_BOT - RC_BAR_H - 6, LCD_WIDTH - 16, b);
    for (i = 0; i < 24; i++)
    {
        int h = p->tot.hour[i] ? 2 + p->tot.hour[i] * (RC_BAR_H - 2) / max
                               : 1;
        int x = RC_BAR_X + i * RC_BAR_P;

        for (j = 0; j < h; j++)
        {
            lcd_set_foreground(i == top && p->tot.hour[i]
                               ? ui_paint_selection_row(j, h)
                               : LCD_RGBPACK(0x78, 0x80, 0x8c));
            lcd_hline(x + 1, x + RC_BAR_P - 2, RC_BAR_BOT - h + j);
        }
        if (i % 6 == 0 || i == 23)
        {
            snprintf(b, sizeof(b), "%d", i);
            rc_text(vp, ui_theme->font_small, LCD_RGBPACK(0xe2, 0xe6, 0xec),
                    x + RC_BAR_P / 2, RC_BAR_BOT + 13, 24, b);
        }
    }
}

static int this_year(void)
{
    struct tm *tm = get_time();

    return valid_time(tm) ? tm->tm_year + 1900 : HISTORY_FIRST;
}

/* Period's order: this year, the ones before with a file, all */
static int year_at(int at)
{
    int y = this_year();

    for (; at > 0 && y; at--)
        y = history_year_before(y);
    return y;
}

static void recap_read(struct recap *p)
{
    int i;

    for (i = 0; i < 3; i++)
        p->have[i] = lib_history(year, i, &p->best[i], 1, &p->tot) > 0;
    if (year)
        snprintf(p->title, sizeof(p->title), "%s %d", str(LANG_IPODUI_RECAP),
                 year);
    else
        snprintf(p->title, sizeof(p->title), "%s: %s",
                 str(LANG_IPODUI_RECAP), str(LANG_IPODUI_HISTORY_ALL));
}

static void recap_draw(struct ui_screen *s, unsigned dirty)
{
    static const short cap[3] = { LANG_IPODUI_RECAP_SONG,
        LANG_IPODUI_RECAP_ARTIST, LANG_IPODUI_RECAP_ALBUM };
    const struct recap *p = s->priv;
    unsigned dim = LCD_RGBPACK(0xe2, 0xe6, 0xec);
    struct viewport vp;
    char b[64];
    int i;

    if (!(dirty & (UI_DIRTY_BODY | UI_DIRTY_BAND)))
        return;
    ui_dark_body(UI_DARK_HDR_H, LCD_HEIGHT - UI_DARK_HDR_H);
    memset(&vp, 0, sizeof(vp));
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT;
    vp.flags = VP_DEFAULT_FLAGS;
    vp.drawmode = DRMODE_FG;
    lcd_set_viewport(&vp);
    for (i = 0; i < p->years; i++)
    {
        lcd_set_foreground(i == p->at ? LCD_WHITE
                                      : LCD_RGBPACK(0x30, 0x36, 0x3e));
        lcd_fillrect((LCD_WIDTH - 10 * p->years + 6) / 2 + 10 * i, RC_DOTS_Y,
                     4, 4);
    }
    if (p->tot.plays == 0)
    {
        rc_text(&vp, ui_theme->font_ui, LCD_WHITE, LCD_WIDTH / 2, 130,
                LCD_WIDTH - 20, str(LANG_IPODUI_HISTORY_NONE));
        lcd_set_viewport(NULL);
        return;
    }
    snprintf(b, sizeof(b), "%d", p->tot.plays);
    rc_text(&vp, ui_theme->font_lyrics, LCD_WHITE, LCD_WIDTH / 4, RC_BIG,
            LCD_WIDTH / 2 - 8, b);
    snprintf(b, sizeof(b), "%d:%02d", (int)(p->tot.secs / 3600),
             (int)(p->tot.secs / 60 % 60));
    rc_text(&vp, ui_theme->font_lyrics, LCD_WHITE, LCD_WIDTH * 3 / 4, RC_BIG,
            LCD_WIDTH / 2 - 8, b);
    rc_text(&vp, ui_theme->font_small, dim, LCD_WIDTH / 4, RC_CAPTION,
            LCD_WIDTH / 2 - 8, str(LANG_IPODUI_HISTORY_PLAYED));
    rc_text(&vp, ui_theme->font_small, dim, LCD_WIDTH * 3 / 4, RC_CAPTION,
            LCD_WIDTH / 2 - 8, str(LANG_IPODUI_HISTORY_TIME));
    for (i = 0; i < 3; i++)
    {
        int cx = RC_COL * i + RC_COL / 2, art = ui_theme->art_box;

        if (!p->have[i])
            continue;
        rc_text(&vp, ui_theme->font_small, dim, cx, RC_ART_Y - 5,
                RC_COL - 4, str(cap[i]));
        ui_rowart_draw(lib_track_art_key(p->best[i].idx), UI_GLYPH_NOTE,
                       cx - art / 2, RC_ART_Y, art, true);
        rc_text(&vp, ui_theme->font_title, LCD_WHITE, cx, RC_ART_Y + art + 14,
                RC_COL - 6, lib_played_label(p->best[i].idx, i, b,
                                             sizeof(b)));
    }
    rc_bars(&vp, p);
    lcd_set_viewport(NULL);
}

static int recap_enter(struct ui_screen *s, const void *arg)
{
    struct recap *p = ui_screen_alloc(s, sizeof(*p));

    (void)arg;
    if (!p)
        return -1;
    for (p->years = 0; year_at(p->years); p->years++)
        if (year_at(p->years) == year)
            p->at = p->years;
    if (!year)
        p->at = p->years;
    p->years++;                         /* all */
    recap_read(p);
    s->title = p->title;
    s->header_w = UI_HEADER_DARK;
    return 0;
}

static int recap_tick(struct ui_screen *s)
{
    struct recap *p = s->priv;

    if (!TIME_BEFORE(current_tick, p->next_art_poll))
    {
        p->next_art_poll = current_tick + HZ;
        if (ui_rowart_poll())
            ui_invalidate(UI_DIRTY_BODY);
    }
    return HZ;
}

static enum ui_result recap_input(struct ui_screen *s,
                                  const struct ui_input *in)
{
    struct recap *p = s->priv;
    int at = p->at + in->wheel_steps;

    if (in->key != UI_KEY_WHEEL)
        return in->key == UI_KEY_SELECT ? UI_HANDLED : UI_IGNORED;
    at = MIN(MAX(at, 0), p->years - 1);
    if (at != p->at)
    {
        p->at = at;
        year = year_at(at);             /* the list below has it too */
        recap_read(p);
        ui_invalidate(UI_DIRTY_HEADER);
        ui_invalidate_band(ui_theme->header_h,
                           LCD_HEIGHT - ui_theme->header_h);
    }
    return UI_HANDLED;
}

static const struct ui_screen_ops recap_screen = {
    .name = "history-recap", .enter = recap_enter, .leave = any_leave,
    .draw = recap_draw, .input = recap_input, .tick = recap_tick,
};

/* -- Charts: months, years, decades, hours -------------------------------- */

enum { CH_MONTHS, CH_YEARS, CH_DECADES, CH_HOURS };
static const short chart_lang[] = {
    LANG_IPODUI_HISTORY_MONTHS, LANG_IPODUI_HISTORY_YEARS,
    LANG_IPODUI_HISTORY_DECADES, LANG_IPODUI_HISTORY_CLOCK,
};

#define CH_MAX      24
#define CH_X        14
#define CH_W        (LCD_WIDTH - 2 * CH_X)
#define CH_BOT      212                 /* the bars stand here */
#define CH_H        120
#define CH_NAME     48                  /* baselines: the bar's name, */
#define CH_PLAYS    68                  /* ... its plays */

struct chart {
    int kind, n, sel, max, drawn;       /* drawn: the bar shown chosen */
    int val[CH_MAX], name[CH_MAX];      /* a month 0..11, a year, an hour */
};
_Static_assert(sizeof(struct chart) <= UI_ARENA_B_HISTORY, "history: arena");

static void chart_read(struct chart *p)
{
    struct lib_played row[CH_MAX];
    struct lib_played_total tot;
    int i, k, y;

    p->n = p->sel = 0;
    p->max = 1;
    switch (p->kind)
    {
    case CH_YEARS:
        for (y = history_year_before(2100); y && p->n < CH_MAX;
             y = history_year_before(y))
        {
            memmove(p->val + 1, p->val, p->n * sizeof(int));
            memmove(p->name + 1, p->name, p->n++ * sizeof(int));
            p->name[0] = y;
            p->val[0] = history_count(y);
        }
        break;
    case CH_DECADES:
        k = lib_history(year, LIB_PLAYED_DECADES, row, CH_MAX, &tot);
        for (; k > 0; k--)              /* by their years */
        {
            struct lib_played *r = row, *first = row;

            for (; r < row + CH_MAX && r - row < p->n + k; r++)
                if (r->when && (!first->when || r->when < first->when))
                    first = r;
            p->name[p->n] = first->when;
            p->val[p->n++] = first->plays;
            first->when = 0;
        }
        break;
    default:
        lib_history(year, LIB_PLAYED_SONGS, row, 1, &tot);
        p->n = p->kind == CH_MONTHS ? 12 : 24;
        for (i = 0; i < p->n; i++)
        {
            p->name[i] = i;
            p->val[i] = p->kind == CH_MONTHS ? tot.month[i] : tot.hour[i];
        }
    }
    for (i = 0; i < p->n; i++)          /* the longest is chosen first */
        if (p->val[i] > p->max)
        {
            p->max = p->val[i];
            p->sel = i;
        }
}

static const char *chart_name(const struct chart *p, int i, bool axis,
                              char *buf, size_t len)
{
    if (p->kind == CH_MONTHS && !axis)
        return str(LANG_MONTH_JANUARY + p->name[i]);
    if (axis && p->kind == CH_MONTHS)
        snprintf(buf, len, "%d", p->name[i] + 1);
    else if (axis && p->n > 6 && p->kind != CH_HOURS)
        snprintf(buf, len, "%02d", p->name[i] % 100);
    else if (p->kind == CH_HOURS && !axis)
        snprintf(buf, len, "%d:00 - %d:00", i, (i + 1) % 24);
    else
        snprintf(buf, len, p->kind == CH_DECADES && !axis ? "%d - %d" : "%d",
                 p->name[i], p->name[i] + 9);
    return buf;
}

static void chart_bar(struct viewport *vp, const struct chart *p, int i)
{
    const struct ui_theme *t = ui_theme;
    int x = CH_X + CH_W * i / p->n, w = CH_W * (i + 1) / p->n - x, j;
    int gap = w > 30 ? w / 5 : w > 10 ? 2 : 1;
    int h = p->val[i] ? 2 + (int)((int64_t)p->val[i] * (CH_H - 2) / p->max)
                      : 1;

    vp->font = t->font_small;
    vp->fg_pattern = t->list_fg;
    lcd_set_viewport(vp);
    for (j = 0; j < h; j++)
    {
        lcd_set_foreground(i == p->sel ? ui_paint_selection_row(j, h)
                           : ui_paint_blend(t->list_bg, t->sel_bg, 6));
        lcd_hline(x + gap, x + w - gap - 1, CH_BOT - h + j);
    }
}

static void chart_label(const struct chart *p, int i)
{
    const struct ui_theme *t = ui_theme;
    int x = CH_X + CH_W * i / p->n, w = CH_W * (i + 1) / p->n - x;
    char b[24];

    lcd_set_foreground(i == p->sel ? t->list_fg : t->list_fg_sub);
    if (p->kind != CH_HOURS || i % 6 == 0 || i == 23)
        ui_paint_text_centre(x + w / 2, CH_BOT + 14, MAX(w, 24),
                             chart_name(p, i, true, b, sizeof(b)));
}

static void chart_ground(struct viewport *vp, int y, int h)
{
    vp->fg_pattern = ui_theme->list_bg;
    vp->drawmode = DRMODE_SOLID;
    lcd_set_viewport(vp);
    lcd_fillrect(0, y, LCD_WIDTH, h);
    vp->drawmode = DRMODE_FG;
}

static void chart_draw(struct ui_screen *s, unsigned dirty)
{
    struct chart *p = s->priv;
    bool all = (dirty & UI_DIRTY_BODY) || p->drawn == p->sel;
    const struct ui_theme *t = ui_theme;
    struct viewport vp;
    char b[40];
    int i;

    if (!(dirty & (UI_DIRTY_BODY | UI_DIRTY_BAND)))
        return;
    memset(&vp, 0, sizeof(vp));
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT;
    vp.flags = VP_DEFAULT_FLAGS;
    if (all)
        chart_ground(&vp, t->header_h, LCD_HEIGHT - t->header_h);
    else                                /* the wheel: the words, two bars */
    {
        chart_ground(&vp, t->header_h, CH_BOT - CH_H - t->header_h);
        chart_ground(&vp, CH_BOT + 1, LCD_HEIGHT - CH_BOT - 1);
    }
    if (p->n == 0)
        rc_text(&vp, t->font_ui, t->list_fg, LCD_WIDTH / 2, 130,
                LCD_WIDTH - 20, str(LANG_IPODUI_HISTORY_NONE));
    else
    {
        rc_text(&vp, t->font_ui, t->list_fg, LCD_WIDTH / 2, CH_NAME,
                LCD_WIDTH - 16, chart_name(p, p->sel, false, b, sizeof(b)));
        snprintf(b, sizeof(b), str(LANG_IPODUI_HISTORY_N), p->val[p->sel]);
        rc_text(&vp, t->font_small, t->list_fg_sub, LCD_WIDTH / 2, CH_PLAYS,
                LCD_WIDTH - 16, b);
        for (i = 0; i < p->n; i++)
            if (all || i == p->sel || i == p->drawn)
                chart_bar(&vp, p, i);
        vp.font = t->font_small;
        lcd_set_viewport(&vp);
        for (i = 0; i < p->n; i++)
            chart_label(p, i);
        p->drawn = p->sel;
        lcd_set_foreground(t->list_sep);
        lcd_hline(CH_X, CH_X + CH_W - 1, CH_BOT);
    }
    lcd_set_viewport(NULL);
}

static int chart_enter(struct ui_screen *s, const void *arg)
{
    struct chart *p = ui_screen_alloc(s, sizeof(*p));

    if (!p)
        return -1;
    p->kind = (int)(intptr_t)arg - 1;
    s->title = str(chart_lang[p->kind]);
    chart_read(p);
    UPDATE_TRACE("history chart kind=%d n=%d max=%d", p->kind, p->n, p->max);
    return 0;
}

static enum ui_result chart_input(struct ui_screen *s,
                                  const struct ui_input *in)
{
    struct chart *p = s->priv;
    int sel = MIN(MAX(p->sel + in->wheel_steps, 0), p->n - 1);

    if (in->key != UI_KEY_WHEEL)
        return in->key == UI_KEY_SELECT ? UI_HANDLED : UI_IGNORED;
    if (p->n && sel != p->sel)
    {
        p->sel = sel;
        ui_invalidate_band(ui_theme->header_h,
                           LCD_HEIGHT - ui_theme->header_h);
    }
    return UI_HANDLED;
}

static const struct ui_screen_ops chart_screen = {
    .name = "history-chart", .enter = chart_enter, .leave = any_leave,
    .draw = chart_draw, .input = chart_input, .tick = NULL,
};

/* -- Clear History -------------------------------------------------------- */

static const short clear_seg[2] = { LANG_DELETE, LANG_CANCEL_0 };
static int clear_at;
static bool cleared;                    /* the page below reads again */

static int clear_enter(struct ui_screen *s, const void *arg)
{
    static char title[24];

    (void)arg;
    clear_at = 1;
    if (year)
        snprintf(title, sizeof(title), "%d", year);
    s->title = year ? title : (const char *)str(LANG_IPODUI_HISTORY_ALL);
    return 0;
}

static void clear_draw(struct ui_screen *s, unsigned dirty)
{
    (void)s;
    if (dirty & UI_DIRTY_BODY)
        ui_prompt_draw(LANG_IPODUI_HISTORY_CLEAR_ASK,
                       LANG_IPODUI_HISTORY_CLEAR_BODY);
    if (dirty & (UI_DIRTY_BODY | UI_DIRTY_BAND))
        ui_seg_draw(clear_seg, 2, clear_at, (dirty & UI_DIRTY_BODY) != 0);
}

static enum ui_result clear_input(struct ui_screen *s,
                                  const struct ui_input *in)
{
    bool click = in->release && !in->long_press;
    int at = clear_at;

    (void)s;
    if (in->key == UI_KEY_WHEEL)
        at += in->wheel_steps;
    else if (in->key == UI_KEY_NEXT || in->key == UI_KEY_PREV)
        at += !click ? 0 : in->key == UI_KEY_NEXT ? 1 : -1;
    else if (in->key == UI_KEY_SELECT)
    {
        if (!click)
            return UI_HANDLED;
        if (at == 0)
        {
            history_clear(year);
            cleared = true;
        }
        return UI_POP;
    }
    else
        return UI_IGNORED;              /* MENU: Cancel */
    at = MIN(MAX(at, 0), 1);
    if (at != clear_at)
    {
        clear_at = at;
        ui_invalidate_band(UI_SEG_Y, UI_SEG_H);
    }
    return UI_HANDLED;
}

static void clear_leave(struct ui_screen *s) { (void)s; }

static const struct ui_screen_ops clear_screen = {
    .name = "history-clear", .enter = clear_enter, .leave = clear_leave,
    .draw = clear_draw, .input = clear_input, .tick = NULL,
};

/* -- The page ------------------------------------------------------------- */

enum { H_YEAR, H_RECAP, H_SONGS, H_ARTISTS, H_ALBUMS, H_GENRES, H_NEW,
       H_MIX, H_MONTHS, H_DECADES, H_CLOCK, H_MARKS, H_PLAYED, H_TIME,
       H_KEEP, H_LASTFM, H_CLEAR, H_N };

/* All Time has no discoveries */
static int row_id(int row)
{
    return row + (!year && row >= H_NEW ? 1 : 0);
}

struct page {
    struct ui_list list;
    struct lib_played_total tot;
    int year;                           /* the one tot is of */
};
_Static_assert(sizeof(struct page) <= UI_ARENA_B_HISTORY, "history: arena");

static const char *page_label(int row, void *data, char *buf, size_t len)
{
    const struct page *p = data;
    char v[48];
    int name;

    switch (row = row_id(row))
    {
    case H_MIX:
        return str(LANG_IPODUI_HISTORY_MIX);
    case H_MONTHS:
        return str(chart_lang[year ? CH_MONTHS : CH_YEARS]);
    case H_DECADES:
        return str(LANG_IPODUI_HISTORY_DECADES);
    case H_CLOCK:
        return str(LANG_IPODUI_HISTORY_CLOCK);
    case H_MARKS:
        return str(LANG_IPODUI_HISTORY_MARKS);
    case H_CLEAR:
        return str(LANG_IPODUI_HISTORY_CLEAR);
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
    case H_RECAP:
        return str(LANG_IPODUI_RECAP);
    case H_KEEP:
        name = LANG_IPODUI_HISTORY_KEEP;
        strlcpy(v, str(global_settings.ipodui_history ? LANG_ON : LANG_OFF),
                sizeof(v));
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
    row = row_id(row);
    return (row >= H_RECAP && row <= H_MARKS && row != H_MIX)
           || row == H_CLEAR;
}

static void page_read(struct page *p)
{
    struct lib_played one;

    lib_history(year, LIB_PLAYED_SONGS, &one, 1, &p->tot);
    p->year = year;
    cleared = false;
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
    struct page *p = s->priv;

    if (p->year != year || cleared)     /* turned in Highlights */
    {
        page_read(p);
        ui_list_set_count(&p->list, H_N - !year);
    }
    draw_list(&((struct page *)s->priv)->list, dirty);
}

static int page_tick(struct ui_screen *s)
{
    return ui_list_tick(&((struct page *)s->priv)->list);
}

/* The period's songs heard most, shuffled */
static void play_mix(void)
{
    struct lib_played row[LIB_PLAYED_MAX];
    struct lib_played_total tot;
    int n = lib_history(year, LIB_PLAYED_SONGS, row, LIB_PLAYED_MAX, &tot);

    if (n > 0 && lib_played_play(row, n, -1) == 0)
        ui_show_wps();
}

static enum ui_result page_input(struct ui_screen *s,
                                 const struct ui_input *in)
{
    struct page *p = s->priv;
    int row = row_id(p->list.selected);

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
            ui_list_set_count(&p->list, H_N - !year);
            ui_invalidate(UI_DIRTY_BODY);
        }
        else if (row == H_MIX)
            play_mix();
        else if (row == H_CLEAR)
            ui_push(&clear_screen, NULL);
        else if (row == H_MARKS)
            ui_push(&top_screen, (void *)(intptr_t)(LIB_PLAYED_MARKS + 1));
        else if (row >= H_MONTHS && row <= H_CLOCK)
            ui_push(&chart_screen, (void *)(intptr_t)
                    (1 + (row == H_CLOCK ? CH_HOURS
                          : row == H_DECADES ? CH_DECADES
                          : year ? CH_MONTHS : CH_YEARS)));
        else if (row == H_KEEP || row == H_LASTFM)
        {
            bool *on = row == H_KEEP ? &global_settings.ipodui_history
                                     : &global_settings.ipodui_lastfm;

            *on = !*on;
            fe_settings_save();
            ui_invalidate(UI_DIRTY_BODY);
        }
        else if (row == H_RECAP)
            ui_push(&recap_screen, NULL);
        else if (row >= H_SONGS && row <= H_NEW)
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
