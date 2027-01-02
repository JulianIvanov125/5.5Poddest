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
 * iPod UI shell: a playlist's new name, and Delete Playlist's question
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
/* Both are pushed by ui_pl_edit_open() from the hold menu of a playlist in
 * /Playlists (playlists.c) and work on its file (otg.h otg_file_rename(),
 * otg_file_delete()).
 *
 * Rename: the name in a field, under it the letters, Latin and Cyrillic
 * (the interface language's first), figures and signs in rows, and three
 * buttons: Space, Delete, Done. The wheel goes through all of them and
 * round, so Done is one step back from the first letter. SELECT types the
 * letter as it is shown: capitals at the start of a name, small ones after;
 * held, it types the capital. As in Search, NEXT is a space and PREV
 * deletes; PLAY is Done. MENU leaves and the name stays.
 *
 * A wheel step repaints the rows of the old and the new letter only.
 * State: the screen arena (UI_ARENA_B_PLNAME). */
#include "config.h"
#include <stdio.h>
#include <string.h>
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "font.h"
#include "lang.h"
#include "logf.h"
#include "rbunicode.h"
#include "ipodui/ipodui.h"
#include "ipodui/theme.h"
#include "ipodui/paint.h"
#include "ipodui/otg.h"
#include "ipodui/plfolder.h"
#include "ipodui/eq_custom.h"
#include "ipodui/screens/screens.h"
#include "ipodui/screens/setwidgets.h"

#define COLS        15
#define CELL_W      20
#define CELL_H      21
#define CELL_X      ((LCD_WIDTH - COLS * CELL_W) / 2)
#define FIELD_X     CELL_X
#define FIELD_Y     30
#define FIELD_W     (COLS * CELL_W)
#define FIELD_H     26
#define FIELD_PAD   6
#define NOTE_Y      57          /* "taken", in the small font */
#define CELL_Y      74
#define ROWS        6
#define BTN_Y       208
#define BTN_H       24
#define BTN_W       (FIELD_W / B_N)
#define KEYS        (COLS * ROWS)
#define NAME_TYPED  100         /* bytes; a longer name only gets shorter */

enum { B_SPACE, B_DELETE, B_DONE, B_N };
static const short btn_lang[B_N] = { LANG_IPODUI_KEY_SPACE, LANG_DELETE,
                                     LANG_IPODUI_KEY_DONE };

#define LATIN_ROWS  2
#define CYR_ROWS    3
static const unsigned short latin[LATIN_ROWS * COLS] = {
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o',
    'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    0xe4, 0xf6, 0xfc, 0xdf,
};
static const unsigned short cyr[CYR_ROWS * COLS] = {
    0x430, 0x431, 0x432, 0x433, 0x491, 0x434, 0x435, 0x454, 0x451, 0x436,
    0x437, 0x438, 0x456, 0x457, 0x439,
    0x43a, 0x43b, 0x43c, 0x43d, 0x43e, 0x43f, 0x440, 0x441, 0x442, 0x443,
    0x444, 0x445, 0x446, 0x447, 0x448,
    0x449, 0x44a, 0x44b, 0x44c, 0x44d, 0x44e, 0x44f,
    '-', '\'', '&', '!', '(', ')', ',', '+',
};
/* what no FAT name can have (? : " / ...) is not here, nor the full stop,
 * which hides a file when it is the first */
static const unsigned short figures[COLS] = {
    '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '#', '@', '=', '_', '~',
};

static int name_what, name_folder;      /* ui_plname_open()'s */

struct plname {
    const char *file;           /* as it is now */
    short sel;                  /* a key, then the buttons */
    short len;
    bool  cyr_first;
    bool  taken;                /* the note shows */
    bool  held;                 /* the capital was typed while held */
    char  name[NAME_TYPED + 28];
};
_Static_assert(sizeof(struct plname) <= UI_ARENA_B_PLNAME,
               "playlist name: arena bound");

static unsigned key_of(const struct plname *p, int k)
{
    int first = (p->cyr_first ? CYR_ROWS : LATIN_ROWS) * COLS;

    if (k < first)
        return p->cyr_first ? cyr[k] : latin[k];
    k -= first;
    first = (LATIN_ROWS + CYR_ROWS) * COLS - first;
    if (k < first)
        return p->cyr_first ? latin[k] : cyr[k];
    return figures[k - first];
}

static unsigned capital(unsigned c)
{
    if ((c >= 'a' && c <= 'z') || (c >= 0xe0 && c <= 0xfe)
        || (c >= 0x430 && c <= 0x44f))
        return c - 0x20;
    if (c >= 0x450 && c <= 0x45f)
        return c - 0x50;
    return c == 0x491 ? 0x490 : c;
}

static void key_text(const struct plname *p, int k, bool big, char *buf)
{
    unsigned c = key_of(p, k);

    *utf8encode(big ? capital(c) : c, (unsigned char *)buf) = '\0';
}

/* -- drawing ------------------------------------------------------------- */

static void full_vp(struct viewport *vp, int font)
{
    memset(vp, 0, sizeof(*vp));
    vp->width = LCD_WIDTH;
    vp->height = LCD_HEIGHT;
    vp->font = font;
    vp->drawmode = DRMODE_SOLID;
    vp->fg_pattern = ui_theme->list_fg;
    vp->bg_pattern = ui_theme->list_bg;
    lcd_set_viewport(vp);
}

static void cell(int x, int y, int w, int h, const char *s, bool sel)
{
    const struct ui_theme *t = ui_theme;
    int tw, th;

    if (sel)
        ui_paint_selection(x, y, w, h);
    lcd_set_foreground(sel ? t->sel_fg : t->list_fg);
    lcd_set_drawmode(DRMODE_FG);
    lcd_getstringsize((const unsigned char *)s, &tw, &th);
    lcd_putsxy(x + (w - tw) / 2, y + (h - th) / 2, (const unsigned char *)s);
    lcd_set_drawmode(DRMODE_SOLID);
}

static void clear_rows(int y, int h)
{
    lcd_set_foreground(ui_theme->list_bg);
    lcd_fillrect(0, y, LCD_WIDTH, h);
}

static void draw_field(const struct plname *p)
{
    const struct ui_theme *t = ui_theme;
    struct viewport vp;
    int w, h, x;

    full_vp(&vp, t->font_ui);
    clear_rows(FIELD_Y, CELL_Y - FIELD_Y);
    lcd_set_foreground(t->list_fg_sub);
    lcd_drawrect(FIELD_X, FIELD_Y, FIELD_W, FIELD_H);
    if (p->taken)
    {
        lcd_setfont(t->font_small);
        lcd_set_drawmode(DRMODE_FG);
        lcd_putsxy(FIELD_X, NOTE_Y, str(name_what == UI_NAME_EQ
                                           ? LANG_IPODUI_NAME_TAKEN
                                           : LANG_IPODUI_PL_NAME_TAKEN));
        lcd_set_drawmode(DRMODE_SOLID);
    }
    /* the name, its end in view, and the cursor */
    vp.x = FIELD_X + FIELD_PAD;
    vp.y = FIELD_Y + 1;
    vp.width = FIELD_W - 2 * FIELD_PAD;
    vp.height = FIELD_H - 2;
    vp.font = t->font_ui;
    lcd_set_viewport(&vp);
    lcd_getstringsize((const unsigned char *)p->name, &w, &h);
    x = MIN(0, vp.width - 3 - w);
    lcd_set_foreground(t->list_fg);
    lcd_set_drawmode(DRMODE_FG);
    lcd_putsxy(x, (vp.height - h) / 2, (const unsigned char *)p->name);
    lcd_set_drawmode(DRMODE_SOLID);
    lcd_vline(x + w + 1, 5, vp.height - 6);
    lcd_set_viewport(NULL);
}

static void draw_row(const struct plname *p, int row)
{
    struct viewport vp;
    char s[8];
    int i, y = CELL_Y + row * CELL_H;

    full_vp(&vp, ui_theme->font_ui);
    if (row == ROWS)
    {
        clear_rows(BTN_Y, BTN_H);
        for (i = 0; i < B_N; i++)
        {
            lcd_set_foreground(ui_theme->list_fg_sub);
            lcd_drawrect(FIELD_X + i * BTN_W + 2, BTN_Y, BTN_W - 4, BTN_H);
            cell(FIELD_X + i * BTN_W + 2, BTN_Y, BTN_W - 4, BTN_H,
                 str(btn_lang[i]), p->sel == KEYS + i);
        }
    }
    else
    {
        clear_rows(y, CELL_H);
        for (i = 0; i < COLS; i++)
        {
            key_text(p, row * COLS + i, p->len == 0, s);
            cell(CELL_X + i * CELL_W, y, CELL_W, CELL_H, s,
                 p->sel == row * COLS + i);
        }
    }
    lcd_set_viewport(NULL);
}

static void row_band(int row, int *y, int *h)
{
    *y = row == ROWS ? BTN_Y : CELL_Y + row * CELL_H;
    *h = row == ROWS ? BTN_H : CELL_H;
}

static void pn_draw(struct ui_screen *s, unsigned dirty)
{
    const struct plname *p = s->priv;
    int by[UI_BANDS_MAX], bh[UI_BANDS_MAX], n = 1, i, row, y, h;

    if (dirty & UI_DIRTY_BODY)
    {
        struct viewport vp;

        by[0] = ui_theme->header_h;
        bh[0] = LCD_HEIGHT - by[0];
        full_vp(&vp, ui_theme->font_ui);
        clear_rows(by[0], bh[0]);
    }
    else if (dirty & UI_DIRTY_BAND)
        n = ui_dirty_bands(by, bh);
    else
        return;
    for (i = 0; i < n; i++)
    {
        if (by[i] < CELL_Y)
            draw_field(p);
        for (row = 0; row <= ROWS; row++)
        {
            row_band(row, &y, &h);
            if (y < by[i] + bh[i] && by[i] < y + h)
                draw_row(p, row);
        }
    }
}

/* -- input --------------------------------------------------------------- */

static void field_changed(struct plname *p, bool was_empty)
{
    p->taken = false;
    if (was_empty != (p->len == 0))     /* the letters' case, too */
        ui_invalidate(UI_DIRTY_BODY);
    else
        ui_invalidate_band(FIELD_Y, CELL_Y - FIELD_Y);
}

static void type_text(struct plname *p, const char *s)
{
    int n = strlen(s);
    bool empty = p->len == 0;

    if (p->len + n > NAME_TYPED || (s[0] == ' ' && empty))
        return;
    memcpy(p->name + p->len, s, n + 1);
    p->len += n;
    field_changed(p, empty);
}

static void delete_last(struct plname *p)
{
    if (p->len == 0)
        return;
    do
        p->len--;
    while (p->len > 0 && (p->name[p->len] & 0xc0) == 0x80);
    p->name[p->len] = '\0';
    field_changed(p, false);
}

static enum ui_result done(struct plname *p)
{
    char to[NAME_TYPED + 40];
    int n = p->len, rc;

    while (n > 0 && (p->name[n - 1] == ' ' || p->name[n - 1] == '.'))
        n--;                            /* FAT drops them */
    if (n == 0)
        return UI_HANDLED;
    if (name_what == UI_NAME_FOLDER || name_what == UI_NAME_NEW_FOLDER)
    {
        n = MIN(n, PLF_NAME - 1);
        while (n > 0 && (p->name[n] & 0xc0) == 0x80)
            n--;                        /* never half a letter */
        snprintf(to, sizeof(to), "%.*s", n, p->name);
        rc = name_what == UI_NAME_FOLDER ? ui_plf_rename(&name_folder, to)
                                         : ui_plf_add(to, &name_folder);
    }
    else if (name_what == UI_NAME_EQ)
    {
        snprintf(to, sizeof(to), "%.*s", n, p->name);
        rc = ui_eq_ten_save(to);
    }
    else if (name_what == UI_NAME_NEW_PL)
    {
        snprintf(to, sizeof(to), "%.*s.m3u8", n, p->name);
        rc = otg_file_new(to);
    }
    else
    {
        snprintf(to, sizeof(to), "%.*s%s", n, p->name, strrchr(p->file, '.'));
        rc = otg_file_rename(p->file, to);
        if (rc == 0)
            ui_plf_file_renamed(p->file, to);
    }
    if (rc > 0)
    {
        p->taken = true;
        ui_invalidate_band(FIELD_Y, CELL_Y - FIELD_Y);
        return UI_HANDLED;
    }
    if (rc == 0 && name_what != UI_NAME_EQ)
        ui_pl_named(name_what, to, name_folder);
    else if (rc < 0)
        logf("ipodui: playlist rename failed");
    return UI_POP;
}

static enum ui_result pn_input(struct ui_screen *s, const struct ui_input *in)
{
    struct plname *p = s->priv;
    int was = p->sel, y, h;
    bool click = in->release && !in->long_press;
    char c[8];

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        p->sel = (p->sel + in->wheel_steps) % (KEYS + B_N);
        if (p->sel < 0)
            p->sel += KEYS + B_N;
        row_band(was < KEYS ? was / COLS : ROWS, &y, &h);
        ui_invalidate_band(y, h);
        row_band(p->sel < KEYS ? p->sel / COLS : ROWS, &y, &h);
        ui_invalidate_band(y, h);
        return UI_HANDLED;

    case UI_KEY_SELECT:
        if (in->release)
            p->held = false;
        if (p->sel < KEYS && (click || (in->long_press && !in->release
                                        && !p->held)))
        {
            p->held = !in->release;
            key_text(p, p->sel, p->len == 0 || !click, c);
            type_text(p, c);
        }
        else if (click && p->sel == KEYS + B_SPACE)
            type_text(p, " ");
        else if (click && p->sel == KEYS + B_DELETE)
            delete_last(p);
        else if (click && p->sel == KEYS + B_DONE)
            return done(p);
        return UI_HANDLED;

    case UI_KEY_NEXT:
        if (click)
            type_text(p, " ");
        return UI_HANDLED;

    case UI_KEY_PREV:
        if (click)
            delete_last(p);
        return UI_HANDLED;

    case UI_KEY_PLAY:
        return click ? done(p) : UI_HANDLED;

    default:
        return UI_IGNORED;              /* MENU: the name stays */
    }
}

void ui_plname_open(int what, const char *file, int folder)
{
    name_what = what;
    name_folder = folder;
    ui_push(&ui_plname_screen, file);
}

static int pn_enter(struct ui_screen *s, const void *arg)
{
    struct plname *p = ui_screen_alloc(s, sizeof(struct plname));
    static const short titles[] = { LANG_IPODUI_RENAME_PL,
        LANG_IPODUI_NEW_PLAYLIST, LANG_IPODUI_RENAME_FOLDER,
        LANG_IPODUI_NEW_FOLDER, LANG_IPODUI_EQ_SAVE };
    const unsigned char *l = str(titles[name_what]);
    const char *dot;

    if (!p)
        return -1;
    p->file = arg;
    dot = name_what == UI_NAME_PL ? strrchr(p->file, '.')
                                  : p->file + strlen(p->file);
    p->len = MIN(dot - p->file, (int)sizeof(p->name) - 1);
    while (p->len > 0 && (p->file[p->len] & 0xc0) == 0x80)
        p->len--;                       /* never half a letter */
    memcpy(p->name, p->file, p->len);
    p->cyr_first = l[0] == 0xd0 || l[0] == 0xd1;
    s->title = (const char *)l;
    return 0;
}

static void pn_leave(struct ui_screen *s)
{
    ui_screen_free(s);
}

const struct ui_screen_ops ui_plname_screen = {
    .name    = "playlist-name",
    .enter   = pn_enter,
    .leave   = pn_leave,
    .draw    = pn_draw,
    .input   = pn_input,
    .timeout = NULL,
    .tick    = NULL,
};

/* -- Delete Playlist ------------------------------------------------------ */

enum { SEG_DELETE, SEG_CANCEL, SEG_N };
static const short seg_lang[SEG_N] = { LANG_DELETE, LANG_CANCEL_0 };

struct pldel {
    const char *file;
    int  seg;
    char title[64];
};
_Static_assert(sizeof(struct pldel) <= UI_ARENA_B_PLNAME,
               "delete playlist: arena bound");

static int pd_enter(struct ui_screen *s, const void *arg)
{
    struct pldel *p = ui_screen_alloc(s, sizeof(struct pldel));

    if (!p)
        return -1;
    p->file = arg;
    p->seg = SEG_CANCEL;
    ui_pl_label(p->file, p->title, sizeof(p->title));
    s->title = p->title;
    return 0;
}

static void pd_draw(struct ui_screen *s, unsigned dirty)
{
    const struct pldel *p = s->priv;

    if (dirty & UI_DIRTY_BODY)
        ui_prompt_draw(LANG_IPODUI_DELETE_PL_ASK, LANG_IPODUI_DELETE_PL_BODY);
    if (dirty & (UI_DIRTY_BODY | UI_DIRTY_BAND))
        ui_seg_draw(seg_lang, SEG_N, p->seg, (dirty & UI_DIRTY_BODY) != 0);
}

static enum ui_result pd_input(struct ui_screen *s, const struct ui_input *in)
{
    struct pldel *p = s->priv;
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
        {
            if (otg_file_delete(p->file) < 0)
                logf("ipodui: playlist delete failed");
            else
                ui_plf_move(p->file, -1);
            ui_pl_changed();
        }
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

const struct ui_screen_ops ui_pldel_screen = {
    .name    = "playlist-delete",
    .enter   = pd_enter,
    .leave   = pn_leave,
    .draw    = pd_draw,
    .input   = pd_input,
    .timeout = NULL,
    .tick    = NULL,
};
