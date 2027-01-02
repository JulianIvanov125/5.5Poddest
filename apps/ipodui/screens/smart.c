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
/* Smart playlists of the user's own, in Smart Mixes: what the songs must
 * have in common, how many and in what order (struct lib_smart). They are
 * worked out from the library whenever they are shown or played, so they
 * follow it. The names are made of the conditions. A page lists Play, the
 * conditions with their values, and Delete; a condition opens its values.
 * The idea is RockWheel's.
 *
 * State: the screen arena (screen_stack.h); the playlists are static. */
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
#include "ipodui/screens/screens.h"

#define SMART_FILE  ROCKBOX_DIR "/smart_playlists.dat"
#define SMART_TMP   ROCKBOX_DIR "/smart_playlists.tmp"
#define SMART_OLD   ROCKBOX_DIR "/smart_playlists.old"
#define SMART_OLD1  0x31505350u         /* "PSP1": without the artist */
#define SMART_MAGIC 0x32505350u         /* "PSP2" */

static struct lib_smart pl[UI_SMART_MAX];
static int pls = -1;                    /* -1: not read yet */
static int changes;

static void smart_read(void)
{
    uint32_t h[2] = { 0, 0 };
    size_t one = sizeof(*pl);
    int fd, i;

    if (pls >= 0)
        return;
    pls = 0;
    safefile_recover(SMART_FILE, SMART_TMP, SMART_OLD);
    fd = open(SMART_FILE, O_RDONLY);
    if (fd < 0)
        return;
    if (read(fd, h, sizeof(h)) == sizeof(h)
        && (h[0] == SMART_MAGIC || h[0] == SMART_OLD1)
        && h[1] <= UI_SMART_MAX)
    {
        if (h[0] == SMART_OLD1)
            one = offsetof(struct lib_smart, artist);
        for (i = 0; i < (int)h[1] && read(fd, &pl[i], one) == (ssize_t)one;
             i++)
            ;
        if (i == (int)h[1])
            pls = i;
    }
    close(fd);
    for (i = 0; i < pls; i++)
    {
        pl[i].genre[sizeof(pl[i].genre) - 1] = '\0';
        pl[i].artist[sizeof(pl[i].artist) - 1] = '\0';
    }
}

static void smart_save(void)
{
    uint32_t h[2] = { SMART_MAGIC, pls };
    int fd = open(SMART_TMP, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    bool ok;

    if (fd < 0)
        return;
    ok = write(fd, h, sizeof(h)) == sizeof(h)
         && write(fd, pl, pls * sizeof(*pl)) == (ssize_t)(pls * sizeof(*pl))
         && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    if (!ok || safefile_replace(SMART_TMP, SMART_FILE, SMART_OLD) < 0)
        safefile_remove(SMART_TMP, SMART_FILE);
    UPDATE_TRACE("smart saved n=%d ok=%d", pls, ok);
}

int ui_smart_count(void)
{
    smart_read();
    return pls;
}

int ui_smart_changes(void) { return changes; }
const struct lib_smart *ui_smart_get(int i) { return &pl[i]; }

/* -- The conditions ------------------------------------------------------- */

enum { F_GENRE, F_ARTIST, F_YEARS, F_STARS, F_PLAYS, F_LAST, F_ADDED, F_LIMIT,
       F_BY, F_N };
/* those chosen from a list of the library, and kept as text */
#define TEXT_FIELD(f)   ((f) <= F_ARTIST)

static char *text_of(struct lib_smart *m, int f, size_t *size)
{
    *size = f == F_GENRE ? sizeof(m->genre) : sizeof(m->artist);
    return f == F_GENRE ? m->genre : m->artist;
}

static const short field_lang[F_N] = {
    LANG_IPODUI_SMART_GENRE, LANG_IPODUI_ORDER_ARTIST,
    LANG_IPODUI_SMART_YEARS, LANG_IPODUI_SMART_RATING,
    LANG_IPODUI_SMART_PLAYS, LANG_IPODUI_SMART_LAST, LANG_IPODUI_SMART_ADDED,
    LANG_IPODUI_SMART_LIMIT, LANG_IPODUI_SMART_BY,
};
static const unsigned char v_plays[] = {
    0, 255, LIB_SMART_FEWER + 3, LIB_SMART_FEWER + 5, LIB_SMART_FEWER + 10,
    1, 3, 5, 10, 25, 50 };
static const unsigned char v_limit[] = { 0, 25, 50, 100, 200 };
static const short v_days[] = { 0, 7, 30, 90, 180, 365 };
static const short by_lang[LIB_SMART_BY_N] = {
    LANG_IPODUI_SMART_RANDOM, LANG_IPODUI_MIX_TOP, LANG_IPODUI_SMART_LEAST,
    LANG_IPODUI_SMART_NEWEST, LANG_IPODUI_SMART_RATED,
    LANG_IPODUI_SMART_OLDEST, LANG_IPODUI_SMART_LOWEST,
    LANG_IPODUI_SMART_FEWEST,
};
/* Years: the decades, the newest of them the 2020s, then the single years,
 * the newest first */
#define DECADES     8
#define YEAR_FIRST  1950
#define YEAR_LAST   2029
static const unsigned char field_n[F_N] = {
    0, 0, 1 + DECADES + YEAR_LAST - YEAR_FIRST + 1, 6, ARRAYLEN(v_plays), 3, ARRAYLEN(v_days), ARRAYLEN(v_limit),
    LIB_SMART_BY_N,
};

/* The value i of field f as text */
static const char *value_text(int f, int i, char *buf, size_t len)
{
    if (i == 0 && f != F_BY)
        return str(f == F_LIMIT ? LANG_IPODUI_SMART_NO_LIMIT
                                : LANG_IPODUI_SMART_ANY);
    switch (f)
    {
    case F_YEARS:
        if (i > DECADES)
            snprintf(buf, len, "%d", YEAR_LAST + DECADES + 1 - i);
        else
            snprintf(buf, len, "%d-%d", 1940 + 10 * i, 1949 + 10 * i);
        break;
    case F_STARS:
        snprintf(buf, len, i < 5 ? "%d+" : "%d", i);
        break;
    case F_PLAYS:
        if (v_plays[i] == 255)
            return str(LANG_IPODUI_SMART_NEVER);
        if (v_plays[i] > LIB_SMART_FEWER)
            snprintf(buf, len, str(LANG_IPODUI_SMART_FEWER),
                     v_plays[i] - LIB_SMART_FEWER);
        else
            snprintf(buf, len, "%d+", v_plays[i]);
        break;
    case F_LAST:
        return str(i == LIB_SMART_LATELY ? LANG_IPODUI_SMART_LATELY
                                         : LANG_IPODUI_SMART_NOT_LATELY);
    case F_ADDED:
        snprintf(buf, len, str(LANG_IPODUI_SMART_DAYS), v_days[i]);
        break;
    case F_LIMIT:
        snprintf(buf, len, str(LANG_IPODUI_N_SONGS), v_limit[i]);
        break;
    default:
        return str(by_lang[i]);
    }
    return buf;
}

static int value_get(const struct lib_smart *m, int f)
{
    int i;

    switch (f)
    {
    case F_YEARS:
        return !m->decade ? 0 : m->one_year ? YEAR_LAST + DECADES + 1
                                              - m->decade
                                            : (m->decade - 1940) / 10;
    case F_STARS:
        return MIN(m->stars, 5);
    case F_PLAYS:
        for (i = ARRAYLEN(v_plays) - 1; i > 0 && v_plays[i] != m->plays; i--)
            ;
        return i;
    case F_LAST:
        return MIN(m->last, 2);
    case F_ADDED:
        for (i = ARRAYLEN(v_days) - 1; i > 0 && v_days[i] != m->days; i--)
            ;
        return i;
    case F_LIMIT:
        for (i = ARRAYLEN(v_limit) - 1; i > 0 && v_limit[i] != m->limit; i--)
            ;
        return i;
    default:
        return MIN(m->by, LIB_SMART_BY_N - 1);
    }
}

static void value_set(struct lib_smart *m, int f, int i)
{
    switch (f)
    {
    case F_YEARS:
        m->one_year = i > DECADES;
        m->decade = m->one_year ? YEAR_LAST + DECADES + 1 - i
                                : i ? 1940 + 10 * i : 0;
        break;
    case F_STARS: m->stars = i; break;
    case F_PLAYS: m->plays = v_plays[i]; break;
    case F_LAST:  m->last = i; break;
    case F_ADDED: m->days = v_days[i]; break;
    case F_LIMIT: m->limit = v_limit[i]; break;
    default:      m->by = i; break;
    }
}

/* "Rock, 1990-1999, 25+": the conditions that are set, in their order */
const char *ui_smart_name(const struct lib_smart *m, char *buf, size_t len)
{
    char v[48], one[80];
    int f;

    strlcpy(buf, m->genre, len);
    if (m->artist[0])
    {
        if (buf[0])
            strlcat(buf, ", ", len);
        strlcat(buf, m->artist, len);
    }
    for (f = F_YEARS; f <= F_ADDED; f++)
    {
        int i = value_get(m, f);

        if (i == 0)
            continue;
        if (f == F_YEARS || f == F_ADDED)
            strlcpy(one, value_text(f, i, v, sizeof(v)), sizeof(one));
        else
            snprintf(one, sizeof(one), "%s: %s", str(field_lang[f]),
                     value_text(f, i, v, sizeof(v)));
        if (buf[0])
            strlcat(buf, ", ", len);
        strlcat(buf, one, len);
    }
    if (!buf[0])
        strlcpy(buf, str(by_lang[value_get(m, F_BY)]), len);
    return buf;
}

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

/* -- A condition's values ------------------------------------------------- */

struct pick {
    struct ui_list list;
    int f;
    int view;                           /* the genres or artists, or 0 */
};
_Static_assert(sizeof(struct pick) <= UI_ARENA_B_SMART, "smart: arena");

static struct lib_smart edited;         /* the open page's playlist */
static struct lib_smart counted;        /* as its songs were counted */

static const char *pick_label(int row, void *data, char *buf, size_t len)
{
    const struct pick *p = data;

    if (TEXT_FIELD(p->f) && row > 0)
        return lib_label(p->view, row - 1, buf, len);
    return value_text(p->f, row, buf, len);
}

static bool no_chevron(int row, void *data)
{
    (void)row; (void)data;
    return false;
}

static int pick_enter(struct ui_screen *s, const void *arg)
{
    struct pick *p = ui_screen_alloc(s, sizeof(*p));
    struct viewport vp;
    char g[sizeof(edited.artist)], *is;
    size_t size;
    int i, n;

    if (!p)
        return -1;
    p->f = (int)(intptr_t)arg - 1;
    s->title = str(field_lang[p->f]);
    n = field_n[p->f];
    is = text_of(&edited, p->f, &size);
    if (TEXT_FIELD(p->f))
    {
        p->view = lib_open(p->f == F_GENRE ? LIB_GENRES : LIB_ARTISTS, NULL);
        n = 1 + (p->view > 0 ? lib_count(p->view) : 0);
    }
    body(&vp);
    ui_list_init(&p->list, &vp, n, pick_label, p);
    p->list.has_chevron = no_chevron;
    if (!TEXT_FIELD(p->f))
        p->list.selected = value_get(&edited, p->f);
    else
        for (i = 1; i < n && is[0]; i++)
            if (!strcasecmp(lib_label(p->view, i - 1, g, size), is))
            {
                p->list.selected = i;
                break;
            }
    ui_list_set_count(&p->list, n);     /* keeps it visible */
    return 0;
}

static void pick_leave(struct ui_screen *s)
{
    struct pick *p = s->priv;

    if (p && p->view > 0)
        lib_close(p->view);
    ui_screen_free(s);
}

static void pick_draw(struct ui_screen *s, unsigned dirty)
{
    draw_list(&((struct pick *)s->priv)->list, dirty);
}

static int pick_tick(struct ui_screen *s)
{
    return ui_list_tick(&((struct pick *)s->priv)->list);
}

static enum ui_result pick_input(struct ui_screen *s,
                                 const struct ui_input *in)
{
    struct pick *p = s->priv;
    int row = p->list.selected;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        wheel(&p->list, in->wheel_steps);
        return UI_HANDLED;
    case UI_KEY_SELECT:
        if (!in->release || in->long_press)
            return UI_HANDLED;
        if (!TEXT_FIELD(p->f))
            value_set(&edited, p->f, row);
        else
        {
            size_t size;
            char g[sizeof(edited.artist)], *is = text_of(&edited, p->f, &size);

            strlcpy(is, row ? lib_label(p->view, row - 1, g, size) : "", size);
        }
        return UI_POP;
    default:
        return UI_IGNORED;
    }
}

static const struct ui_screen_ops pick_screen = {
    .name = "smart-pick", .enter = pick_enter, .leave = pick_leave,
    .draw = pick_draw, .input = pick_input, .tick = pick_tick,
};

/* -- A playlist's page ---------------------------------------------------- */

#define ROW_PLAY    0
#define ROW_FIELDS  1
#define ROW_DELETE  (ROW_FIELDS + F_N)

struct page {
    struct ui_list list;
    int no;                             /* its place in pl[], or -1: new */
    int songs, gen;
};
_Static_assert(sizeof(struct page) <= UI_ARENA_B_SMART, "smart: arena");

static const char *page_label(int row, void *data, char *buf, size_t len)
{
    const struct page *p = data;
    char v[64], n[64];
    const char *is;
    size_t size;

    if (row == ROW_DELETE)
        return str(LANG_IPODUI_SMART_DELETE);
    if (row == ROW_PLAY)
    {
        snprintf(v, sizeof(v), str(LANG_IPODUI_N_SONGS), p->songs);
        snprintf(buf, len, "%s%c%s", str(LANG_IPODUI_SMART_PLAY),
                 UI_VALUE_SEP, v);
        return buf;
    }
    row -= ROW_FIELDS;
    snprintf(buf, len, "%s%c%s", str(field_lang[row]), UI_VALUE_SEP,
             TEXT_FIELD(row) && (is = text_of(&edited, row, &size))[0] ? is
             : value_text(row, TEXT_FIELD(row) ? 0 : value_get(&edited, row),
                          n, sizeof(n)));
    return buf;
}

static void page_count(struct page *p)
{
    int rep;

    counted = edited;
    p->gen = lib_generation();
    p->songs = lib_smart_count(&edited, &rep);
}

static int page_enter(struct ui_screen *s, const void *arg)
{
    static const struct lib_smart fresh = { .limit = 50 };
    struct page *p;
    struct viewport vp;

    smart_read();
    p = ui_screen_alloc(s, sizeof(*p));
    if (!p)
        return -1;
    p->no = (int)(intptr_t)arg - 1;
    if (p->no >= pls)
        p->no = -1;
    edited = p->no < 0 ? fresh : pl[p->no];
    s->title = str(LANG_IPODUI_SMART);
    page_count(p);
    body(&vp);
    ui_list_init(&p->list, &vp, p->no < 0 ? ROW_DELETE : ROW_DELETE + 1,
                 page_label, p);
    p->list.has_chevron = no_chevron;   /* the values are there */
    if (p->no < 0)
        p->list.selected = ROW_FIELDS;
    return 0;
}

/* Keeps the changes: a new one that was left as it came is none */
static void page_keep(struct page *p)
{
    static const struct lib_smart fresh = { .limit = 50 };

    if (p->no < 0)
    {
        if (!memcmp(&edited, &fresh, sizeof(fresh)) || pls >= UI_SMART_MAX)
            return;
        p->no = pls++;
        ui_list_set_count(&p->list, ROW_DELETE + 1);
    }
    else if (!memcmp(&edited, &pl[p->no], sizeof(edited)))
        return;
    pl[p->no] = edited;
    changes++;
    smart_save();
}

static void page_leave(struct ui_screen *s)
{
    ui_screen_free(s);
}

static void page_draw(struct ui_screen *s, unsigned dirty)
{
    struct page *p = s->priv;

    if ((dirty & UI_DIRTY_BODY)
        && (memcmp(&counted, &edited, sizeof(edited))
            || p->gen != lib_generation()))
    {
        page_count(p);
        page_keep(p);
    }
    draw_list(&p->list, dirty);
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
        if (row == ROW_PLAY)
        {
            struct lib_smart m = edited;    /* playing yields */

            if (p->songs > 0 && lib_smart_play(&m) == 0)
                ui_show_wps();
            return UI_HANDLED;
        }
        if (row == ROW_DELETE)
        {
            if (p->no >= 0 && p->no < pls)
            {
                memmove(&pl[p->no], &pl[p->no + 1],
                        (--pls - p->no) * sizeof(*pl));
                changes++;
                smart_save();
            }
            return UI_POP;
        }
        ui_push(&pick_screen, (void *)(intptr_t)(row - ROW_FIELDS + 1));
        return UI_HANDLED;
    default:
        return UI_IGNORED;
    }
}

const struct ui_screen_ops ui_smart_screen = {
    .name = "smart", .enter = page_enter, .leave = page_leave,
    .draw = page_draw, .input = page_input, .tick = page_tick,
};
