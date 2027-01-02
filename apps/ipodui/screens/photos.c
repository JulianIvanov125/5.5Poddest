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
/* Photos: the pictures a computer synced. The albums, as a list; an
 * album's thumbnails; a photo on the whole screen, where the wheel goes
 * through the album and the centre button starts a slide show.
 * The idea and the formats are RockWheel's (photodb_core.h).
 *
 * The database is read into an index once after a sync; the screens hold
 * no more than a page of it, and read their pictures into the strip.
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
#include "viewport.h"
#include "string-extra.h"
#include "lang.h"
#include "file.h"
#include "dir.h"
#include "rbpaths.h"
#include "storage.h"
#include "audio.h"
#include "backlight.h"
#include "powermgmt.h"
#include "settings.h"
#include "ipodui/ipodui.h"
#include "ipodui/theme.h"
#include "ipodui/anim.h"
#include "ipodui/header.h"
#include "ipodui/list.h"
#include "ipodui/panelart.h"
#include "ipodui/photodb_core.h"
#include "ipodui/preview.h"
#include "ipodui/anim.h"
#include "ipodui/screens/panels.h"
#include "ipodui/screens/screens.h"

#define PHOTO_DIR   "/Photos"
#define PHOTO_DB    "Photo Database"
#define INDEX_FILE  ROCKBOX_DIR "/photos.idx"
#define INDEX_TMP   ROCKBOX_DIR "/photos.new"

/* -- the index ------------------------------------------------------------- */

static void pane_forget(void);

#define WINDOW      8192                /* of the database, at a time */

struct reader {
    int fd, out;
    uint32_t at, have;
    unsigned char *buf;
};

static bool rd(void *ctx, uint32_t pos, void *buf, uint32_t len)
{
    struct reader *r = ctx;
    unsigned char *to = buf;

    while (len > 0)
    {
        uint32_t n;

        if (pos < r->at || pos >= r->at + r->have)
        {
            int got;

            r->at = pos & ~(uint32_t)(WINDOW - 1);
            r->have = 0;
            if (lseek(r->fd, r->at, SEEK_SET) < 0
                || (got = read(r->fd, r->buf, WINDOW)) <= 0)
                return false;
            r->have = got;
            if (pos >= r->at + r->have)
                return false;
        }
        n = MIN(len, r->at + r->have - pos);
        memcpy(to, r->buf + (pos - r->at), n);
        to += n;
        pos += n;
        len -= n;
    }
    return true;
}

static bool wr(void *ctx, const void *buf, uint32_t len)
{
    struct reader *r = ctx;

    return write(r->out, buf, len) == (ssize_t)len;
}

/* The database's size and date; false: nothing was synced */
static bool db_stamp(uint32_t *size, uint32_t *stamp)
{
    DIR *d = opendir(PHOTO_DIR);
    struct dirent *e;
    bool found = false;

    if (!d)
        return false;
    while (!found && (e = readdir(d)) != NULL)
        if (!strcasecmp(e->d_name, PHOTO_DB))
        {
            struct dirinfo info = dir_get_info(d, e);

            *size = info.size;
            *stamp = (uint32_t)info.mtime;
            found = true;
        }
    closedir(d);
    return found;
}

static int index_open(struct pdb_head *h)
{
    int fd = open(INDEX_FILE, O_RDONLY);

    if (fd < 0)
        return -1;
    if (read(fd, h, sizeof(*h)) != sizeof(*h) || h->magic != PDB_MAGIC
        || h->albums > PDB_ALBUMS_MAX)
    {
        close(fd);
        return -1;
    }
    return fd;
}

/* Opens the index, made anew if the database is not the one it is of */
static int index_get(struct pdb_head *h)
{
    struct pdb_io io = { NULL, rd, wr };
    struct reader r;
    uint32_t size, stamp;
    unsigned char *strip;
    bool kept;
    int fd, n = -1;

    if (!db_stamp(&size, &stamp))
        return -1;
    fd = index_open(h);
    if (fd >= 0 && h->size == size && h->stamp == stamp)
        return fd;
    if (fd >= 0)
        close(fd);
    strip = ui_strip_claim(UI_STRIP_OWNER_PHOTOS, &kept);
    if (!strip)
        return -1;
    memset(&r, 0, sizeof(r));
    r.buf = strip;
    r.fd = open(PHOTO_DIR "/" PHOTO_DB, O_RDONLY);
    r.out = open(INDEX_TMP, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    io.ctx = &r;
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    cpu_boost(true);
#endif
    if (r.fd >= 0 && r.out >= 0)
        n = pdb_build(&io, size, stamp, strip + WINDOW,
                      UI_STRIP_SIZE - WINDOW);
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    cpu_boost(false);
#endif
    if (r.fd >= 0)
        close(r.fd);
    if (r.out >= 0 && close(r.out) < 0)
        n = -1;
    ui_strip_put();
    UPDATE_TRACE("photos index photos=%d size=%lu", n, (unsigned long)size);
    if (n < 0)
    {
        remove(INDEX_TMP);
        return -1;
    }
    remove(INDEX_FILE);
    if (rename(INDEX_TMP, INDEX_FILE) < 0)
        return -1;
    pane_forget();                      /* another first photo */
    return index_open(h);
}

/* 'n' of the index's photos from 'first' on */
static bool index_photos(int fd, const struct pdb_head *h, uint32_t first,
                         struct pdb_photo *p, int n)
{
    off_t at = sizeof(*h) + h->albums * sizeof(struct pdb_album)
               + (off_t)first * sizeof(*p);

    return lseek(fd, at, SEEK_SET) >= 0
           && read(fd, p, n * sizeof(*p)) == (ssize_t)(n * sizeof(*p));
}

/* The file with pictures of that format, at 'at' */
static int pictures_open(int format, int file, uint32_t at)
{
    char path[48];
    int fd;

    if (file == 0)
        return -1;
    snprintf(path, sizeof(path), PHOTO_DIR "/Thumbs/F%d_%d.ithmb", format,
             file);
    fd = open(path, O_RDONLY);
    if (fd >= 0 && lseek(fd, at, SEEK_SET) < 0)
    {
        close(fd);
        fd = -1;
    }
    return fd;
}

/* The main menu asks at every redraw, the first one after a sleep too,
 * with the card's power cut: the card is asked once, and again after a
 * computer had it */
static signed char any = -1;

bool ui_photos_any(void)
{
    if (any < 0)
        any = file_exists(PHOTO_DIR "/" PHOTO_DB);
    return any;
}

void ui_photos_forget(void)
{
    any = -1;
    pane_forget();
}

/* -- the albums ------------------------------------------------------------ */

#define THUMB_BYTES (PDB_THUMB_W * PDB_THUMB_H * 2)

struct photos {
    struct ui_list list;
    int n;
    struct pdb_album album[PDB_ALBUMS_MAX];
};

_Static_assert(sizeof(struct photos) <= UI_ARENA_B_PHOTOS, "photos: arena");

/* what the pushed screens show: set just before the push */
static struct pdb_album ph_album;
static int ph_at;                       /* the photo of it seen last */

static const char *album_name(const struct pdb_album *a)
{
    return a->name[0] ? a->name
                      : (const char *)str(LANG_IPODUI_ALL_PHOTOS);
}

static const char *al_label(int row, void *data, char *buf, size_t len)
{
    const struct photos *p = data;

    (void)buf; (void)len;
    return album_name(&p->album[row]);
}

static const char *al_sublabel(int row, void *data, char *buf, size_t len)
{
    const struct photos *p = data;

    snprintf(buf, len, str(LANG_IPODUI_N_PHOTOS), (int)p->album[row].count);
    return buf;
}

static bool al_chevron(int row, void *data)
{
    (void)row; (void)data;
    return true;
}

/* The album's first photo */
static bool al_thumb(int row, void *data, int size, bool fetch)
{
    const struct photos *p = data;
    const int x = (size - PDB_THUMB_W) / 2, y = (size - PDB_THUMB_H) / 2;
    fb_data px[4 * PDB_THUMB_W];
    struct pdb_photo ph;
    struct pdb_head h;
    int fd, i, n;

    lcd_set_foreground(LCD_RGBPACK(0x18, 0x1a, 0x20));
    lcd_fillrect(0, 0, size, size);
    if (!fetch)
        return false;
    fd = index_open(&h);
    if (fd < 0)
        return true;
    i = index_photos(fd, &h, p->album[row].first, &ph, 1);
    close(fd);
    fd = i ? pictures_open(PDB_THUMB, ph.thumb_file, ph.thumb) : -1;
    if (fd < 0)
        return true;
    for (i = 0; i < PDB_THUMB_H; i += n)
    {
        n = MIN(4, PDB_THUMB_H - i);
        if (read(fd, px, n * PDB_THUMB_W * 2) != n * PDB_THUMB_W * 2)
            break;
        lcd_bitmap(px, x, y + i, PDB_THUMB_W, n);
    }
    close(fd);
    return true;
}

static void al_read(struct photos *p)
{
    struct pdb_head h;
    int fd = index_get(&h);

    p->n = 0;
    if (fd < 0)
        return;
    if (read(fd, p->album, h.albums * sizeof(p->album[0]))
        == (ssize_t)(h.albums * sizeof(p->album[0])))
        p->n = h.albums;
    close(fd);
}

static int al_enter(struct ui_screen *s, const void *arg)
{
    const struct ui_theme *t = ui_theme;
    struct photos *p = ui_screen_alloc(s, sizeof(struct photos));
    struct viewport vp;
    struct ui_row_style st;

    (void)arg;
    if (!p)
        return -1;
    s->title = str(LANG_IPODUI_PHOTOS);
    al_read(p);
    memset(&vp, 0, sizeof(vp));
    vp.y = t->header_h;
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT - t->header_h;
    ui_list_init(&p->list, &vp, p->n, al_label, p);
    memset(&st, 0, sizeof(st));
    st.rows = t->list_rows_art;
    st.thumb = t->art_box;
    st.text_x = t->art_text_x;
    st.flags = UI_ROW_TWO_LINE | UI_ROW_SEP;
    ui_list_set_style(&p->list, &st);
    p->list.get_sublabel = al_sublabel;
    p->list.draw_thumb = al_thumb;
    p->list.has_chevron = al_chevron;
    return 0;
}

static void ph_leave(struct ui_screen *s)
{
    ui_screen_free(s);
}

static void draw_none(void)
{
    const struct ui_theme *t = ui_theme;
    const char *s = str(LANG_IPODUI_NO_PHOTOS);
    struct viewport vp;
    int w, h;

    memset(&vp, 0, sizeof(vp));
    viewport_set_fullscreen(&vp, SCREEN_MAIN);
    vp.y = t->header_h;
    vp.height = LCD_HEIGHT - vp.y;
    vp.bg_pattern = t->list_bg;
    vp.fg_pattern = t->list_fg_dim;
    vp.drawmode = DRMODE_SOLID;
    vp.font = t->font_ui;
    lcd_set_viewport(&vp);
    lcd_clear_viewport();
    vp.drawmode = DRMODE_FG;
    lcd_getstringsize(s, &w, &h);
    lcd_putsxy(MAX(0, (vp.width - w) / 2), (vp.height - h) / 2, s);
    lcd_set_viewport(NULL);
}

static void al_draw(struct ui_screen *s, unsigned dirty)
{
    struct photos *p = s->priv;
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX], i, n;

    if (p->n == 0)
        draw_none();
    else if (dirty & UI_DIRTY_BODY)
        ui_list_draw(&p->list, p->list.vp.y, p->list.vp.height);
    else if (dirty & UI_DIRTY_BAND)
        for (i = 0, n = ui_dirty_bands(y, h); i < n; i++)
            ui_list_draw(&p->list, y[i], h[i]);
}

static int al_tick(struct ui_screen *s)
{
    struct photos *p = s->priv;

    return p->n ? ui_list_tick(&p->list) : TIMEOUT_BLOCK;
}

static enum ui_result al_input(struct ui_screen *s, const struct ui_input *in)
{
    struct photos *p = s->priv;
    int y[2], h[2], i, n;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        n = p->n ? ui_list_move(&p->list, in->wheel_steps, y, h) : 0;
        for (i = 0; i < n; i++)
            ui_invalidate_band(y[i], h[i]);
        return UI_HANDLED;

    case UI_KEY_SELECT:
        if (in->release && !in->long_press && p->n)
        {
            ph_album = p->album[p->list.selected];
            ph_at = 0;
            ui_push(&ui_photogrid_screen, NULL);
        }
        return UI_HANDLED;

    default:
        return UI_IGNORED;
    }
}

const struct ui_screen_ops ui_photos_screen = {
    .name    = "photos",
    .enter   = al_enter,
    .leave   = ph_leave,
    .draw    = al_draw,
    .input   = al_input,
    .timeout = NULL,
    .tick    = al_tick,
};

/* -- an album's thumbnails ------------------------------------------------- */

#define COLS    6
#define ROWS    5
#define GAP     3
#define STEP_X  (PDB_THUMB_W + GAP)
#define STEP_Y  (PDB_THUMB_H + GAP)
#define EDGE    2                       /* before the first column and row */
#define SLOTS   ((ROWS + 1) * COLS)     /* a row more: turning back */

struct phgrid {
    int count, sel, top;                /* top: the first row shown */
    int slot[SLOTS];                    /* whose picture is in the strip */
};

_Static_assert(sizeof(struct phgrid) <= UI_ARENA_B_PHGRID, "phgrid: arena");
_Static_assert(SLOTS * THUMB_BYTES <= UI_STRIP_SIZE, "phgrid: strip");

static int cell_y(const struct phgrid *g, int i)
{
    return ui_theme->header_h + EDGE + (i / COLS - g->top) * STEP_Y;
}

static void grid_see(struct phgrid *g)
{
    int row = g->sel / COLS;

    if (row < g->top)
        g->top = row;
    else if (row >= g->top + ROWS)
        g->top = row - ROWS + 1;
}

/* The page's pictures that are not in the strip yet */
static void grid_fetch(struct phgrid *g, unsigned char *strip)
{
    struct pdb_photo p[COLS * ROWS];
    struct pdb_head h;
    int first = g->top * COLS, n = MIN(COLS * ROWS, g->count - first);
    int i, k, fd, pic = -1, file = 0;
    uint32_t at = 0;

    for (i = 0; i < n && g->slot[(first + i) % SLOTS] == first + i; i++)
        ;
    if (i == n || (fd = index_open(&h)) < 0)
        return;
    if (!index_photos(fd, &h, ph_album.first + first, p, n))
        n = 0;
    close(fd);
    for (; i < n; i++)
    {
        unsigned char *to;

        k = (first + i) % SLOTS;
        if (g->slot[k] == first + i)
            continue;
        to = strip + k * THUMB_BYTES;
        if (pic < 0 || p[i].thumb_file != file)
        {
            if (pic >= 0)
                close(pic);
            file = p[i].thumb_file;
            at = p[i].thumb;
            pic = pictures_open(PDB_THUMB, file, at);
        }
        else if (p[i].thumb != at)
        {
            at = p[i].thumb;
            lseek(pic, at, SEEK_SET);
        }
        if (pic < 0 || read(pic, to, THUMB_BYTES) != THUMB_BYTES)
            memset(to, 0x42, THUMB_BYTES);      /* grey */
        at += THUMB_BYTES;
        g->slot[k] = first + i;
    }
    if (pic >= 0)
        close(pic);
}

static void grid_draw_rows(struct phgrid *g, unsigned char *strip, int y,
                           int h)
{
    int i = g->top * COLS, end = MIN(g->count, i + COLS * ROWS), k;

    lcd_set_drawmode(DRMODE_SOLID);
    lcd_set_foreground(ui_theme->list_bg);
    lcd_fillrect(0, y, LCD_WIDTH, h);
    for (; i < end; i++)
    {
        int cy = cell_y(g, i);

        if (cy < y + h && cy + PDB_THUMB_H > y)
            lcd_bitmap((fb_data *)(strip + i % SLOTS * THUMB_BYTES),
                       EDGE + i % COLS * STEP_X, cy, PDB_THUMB_W,
                       PDB_THUMB_H);
    }
    lcd_set_foreground(ui_accent(LCD_RGBPACK(0x1e, 0x6c, 0xdc)));
    for (k = -EDGE; k < 1; k++)
        lcd_drawrect(EDGE + g->sel % COLS * STEP_X + k, cell_y(g, g->sel) + k,
                     PDB_THUMB_W - 2 * k, PDB_THUMB_H - 2 * k);
}

static int grid_enter(struct ui_screen *s, const void *arg)
{
    struct phgrid *g = ui_screen_alloc(s, sizeof(struct phgrid));

    (void)arg;
    if (!g)
        return -1;
    s->title = album_name(&ph_album);
    g->count = ph_album.count;
    memset(g->slot, 0xff, sizeof(g->slot));
    return 0;
}

static void grid_draw(struct ui_screen *s, unsigned dirty)
{
    struct phgrid *g = s->priv;
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX], i, n;
    unsigned char *strip;
    bool kept;

    if (!(dirty & (UI_DIRTY_BODY | UI_DIRTY_BAND)))
        return;
    if (ph_at != g->sel)                /* turned to on the whole screen */
    {
        g->sel = ph_at;
        grid_see(g);
        dirty |= UI_DIRTY_BODY;
    }
    strip = ui_strip_claim(UI_STRIP_OWNER_PHOTOS, &kept);
    if (!strip)
        return;
    if (!kept)
        memset(g->slot, 0xff, sizeof(g->slot));
    grid_fetch(g, strip);
    lcd_set_viewport(NULL);
    if (dirty & UI_DIRTY_BODY)
        grid_draw_rows(g, strip, ui_theme->header_h,
                       LCD_HEIGHT - ui_theme->header_h);
    else
        for (i = 0, n = ui_dirty_bands(y, h); i < n; i++)
            grid_draw_rows(g, strip, y[i], h[i]);
    ui_strip_put();
}

static enum ui_result grid_input(struct ui_screen *s,
                                 const struct ui_input *in)
{
    struct phgrid *g = s->priv;
    int was = g->sel, top = g->top;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        g->sel = MIN(MAX(was + in->wheel_steps, 0), g->count - 1);
        if (g->sel == was)
            return UI_HANDLED;
        ph_at = g->sel;
        grid_see(g);
        if (g->top != top)
            ui_invalidate(UI_DIRTY_BODY);
        else
        {
            ui_invalidate_band(cell_y(g, was) - EDGE, STEP_Y + 1);
            ui_invalidate_band(cell_y(g, g->sel) - EDGE, STEP_Y + 1);
        }
        return UI_HANDLED;

    case UI_KEY_SELECT:
        if (in->release && !in->long_press)
            ui_push(&ui_photo_screen, NULL);
        return UI_HANDLED;

    default:
        return UI_IGNORED;
    }
}

const struct ui_screen_ops ui_photogrid_screen = {
    .name    = "photogrid",
    .enter   = grid_enter,
    .leave   = ph_leave,
    .draw    = grid_draw,
    .input   = grid_input,
    .timeout = NULL,
    .tick    = NULL,
};

/* -- a photo --------------------------------------------------------------- */

#define FULL_BYTES  (PDB_FULL_W * PDB_FULL_H * 2)
#define SHOW_TICKS  (global_settings.ipodui_slide_secs * HZ)

struct phview {
    int  in_strip;                      /* the photo there, or -1 */
    bool play;
    long next;
};

_Static_assert(sizeof(struct phview) <= UI_ARENA_B_PHVIEW, "phview: arena");
_Static_assert(FULL_BYTES <= UI_STRIP_SIZE, "phview: strip");
_Static_assert(PDB_FULL_W == LCD_WIDTH && PDB_FULL_H == LCD_HEIGHT,
               "phview: screen");

static int view_enter(struct ui_screen *s, const void *arg)
{
    struct phview *v = ui_screen_alloc(s, sizeof(struct phview));

    (void)arg;
    if (!v)
        return -1;
    v->in_strip = -1;
    s->title = album_name(&ph_album);
    s->header_w = UI_HEADER_NONE;
    return 0;
}

/* The whole picture at 'to', or false */
static bool view_read(int i, void *to)
{
    struct pdb_photo p;
    struct pdb_head h;
    int fd = index_open(&h);
    bool ok;

    if (fd < 0)
        return false;
    ok = index_photos(fd, &h, ph_album.first + i, &p, 1);
    close(fd);
    fd = ok ? pictures_open(PDB_FULL, p.full_file, p.full) : -1;
    if (fd < 0)
        return false;
    ok = read(fd, to, FULL_BYTES) == FULL_BYTES;
    close(fd);
    return ok;
}

static void view_draw(struct ui_screen *s, unsigned dirty)
{
    struct phview *v = s->priv;
    bool kept;
    fb_data *strip;

    if (!(dirty & (UI_DIRTY_BODY | UI_DIRTY_BAND)))
        return;
    strip = ui_strip_claim(UI_STRIP_OWNER_PHOTO, &kept);
    if (!strip)
        return;
    if (!kept || v->in_strip != ph_at)
    {
        bool ok = view_read(ph_at, strip);

        if (!ok)
            memset(strip, 0, FULL_BYTES);
        v->in_strip = ph_at;
        UPDATE_TRACE("photo %d of %lu ok=%d", ph_at + 1,
                     (unsigned long)ph_album.count, ok);
    }
    memcpy(FBADDR(0, 0), strip, FULL_BYTES);
    ui_strip_put();
}

static int view_tick(struct ui_screen *s)
{
    struct phview *v = s->priv;

    if (!v->play)
        return TIMEOUT_BLOCK;
    backlight_on();                     /* nobody touches it */
    reset_poweroff_timer();
    if (!TIME_BEFORE(current_tick, v->next))
    {
        v->next = current_tick + SHOW_TICKS;
        ph_at = (ph_at + 1 + (global_settings.ipodui_slide_random
                              ? rand() % ((int)ph_album.count - 1) : 0))
                % (int)ph_album.count;
        ui_invalidate(UI_DIRTY_BODY);
        return 1;
    }
    return MIN(HZ, v->next - current_tick);
}

static enum ui_result view_input(struct ui_screen *s,
                                 const struct ui_input *in)
{
    struct phview *v = s->priv;
    int at;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        at = MIN(MAX(ph_at + in->wheel_steps, 0), (int)ph_album.count - 1);
        v->next = current_tick + SHOW_TICKS;
        if (at != ph_at)
        {
            ph_at = at;
            ui_invalidate(UI_DIRTY_BODY);
        }
        return UI_HANDLED;

    case UI_KEY_SELECT:
        if (in->release && !in->long_press)
        {
            v->play = !v->play && ph_album.count > 1;
            /* the next one soon: the sign that it runs */
            v->next = current_tick + HZ / 2;
            UPDATE_TRACE("photo show=%d", v->play);
        }
        return UI_HANDLED;

    default:
        return UI_IGNORED;
    }
}

const struct ui_screen_ops ui_photo_screen = {
    .name    = "photo",
    .enter   = view_enter,
    .leave   = ph_leave,
    .draw    = view_draw,
    .input   = view_input,
    .timeout = NULL,
    .tick    = view_tick,
};

/* -- the main menu's panel ------------------------------------------------- */

/* The middle of the first photo, kept in RAM: read at every arrival on the
 * row (a hundred and twenty reads of two lines) it held the menu for a
 * quarter of a second, and after a sleep till the card had its power. */
#define PANE_PART   48                  /* lines a call: 30,720 B */

static fb_data pane[UI_PANEL_W * UI_PANEL_H];
static short pane_rows;                 /* read so far; -1: no photo */
static int pane_file;
static uint32_t pane_at;

static void pane_forget(void)
{
    pane_rows = 0;
}

bool ui_photos_pane_part(void)
{
    /* whole sectors into a cache line's alignment: by DMA */
    static fb_data part[PANE_PART * PDB_FULL_W] __attribute__((aligned(16)));
    int fd, n, y;

    if (pane_rows < 0 || pane_rows >= UI_PANEL_H)
        return false;
    if (pane_rows == 0)
    {
        struct pdb_photo ph;
        struct pdb_head h;
        bool ok;

        fd = index_open(&h);
        ok = fd >= 0 && h.photos > 0 && index_photos(fd, &h, 0, &ph, 1);
        if (fd >= 0)
            close(fd);
        if (!ok)
        {
            pane_rows = -1;
            return false;
        }
        pane_file = ph.full_file;
        pane_at = ph.full;
    }
    n = MIN(PANE_PART, UI_PANEL_H - pane_rows);
    fd = pictures_open(PDB_FULL, pane_file,
                       pane_at + pane_rows * PDB_FULL_W * sizeof(fb_data));
    if (fd < 0 || read(fd, part, n * PDB_FULL_W * sizeof(fb_data))
                  != (ssize_t)(n * PDB_FULL_W * sizeof(fb_data)))
        n = -1;
    if (fd >= 0)
        close(fd);
    if (n < 0)
    {
        pane_rows = -1;
        return false;
    }
    for (y = 0; y < n; y++)
        memcpy(pane + (pane_rows + y) * UI_PANEL_W,
               part + y * PDB_FULL_W + (PDB_FULL_W - UI_PANEL_W) / 2,
               UI_PANEL_W * sizeof(fb_data));
    pane_rows += n;
    UPDATE_TRACE("photos pane rows=%d", pane_rows);
    return pane_rows < UI_PANEL_H;
}

/* The sun's tile until the index is made, and while music plays from a
 * sleeping disk */
static int panel_draw(const struct ui_panel *p, const void *arg, long phase)
{
    (void)arg; (void)phase;
    if (!(audio_status() & AUDIO_STATUS_PLAY) || storage_disk_is_active())
        while (ui_photos_pane_part())
            ;
    if (pane_rows >= UI_PANEL_H)
    {
        lcd_set_viewport(p->vp);
        lcd_bitmap(pane, 0, 0, UI_PANEL_W, UI_PANEL_H);
    }
    else
        ui_panel_draw_tile(p, str(LANG_IPODUI_PHOTOS), PANELART_SUN, NULL);
    return TIMEOUT_BLOCK;
}

const struct ui_preview_ops ui_preview_photos = {
    "photos", panel_draw, NAV_REST_COVER, UI_PANEL_XFADE };
