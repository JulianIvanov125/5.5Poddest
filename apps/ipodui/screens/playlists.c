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
 * iPod UI shell: Playlists (Music > Playlists)
 *
 *
 * Rows: "On-The-Go" first (~, as the 7G keeps it with the user's lists),
 * then every .m3u / .m3u8 file directly under /Playlists, by name without
 * the extension, and the playlists iTunes synced (UI_PL_ITDIR, made from
 * its database by the library thread), sorted case-insensitively. The
 * directories are read once
 * when the screen opens (and again after On-The-Go's Save Playlist added
 * a file, ui_pl_changed()), into the screen's state (names packed, at
 * most PL_MAX files / PL_BYTES of names), never while scrolling.
 * Selecting a playlist replaces the current playlist with it and plays it
 * from the top; selecting On-The-Go opens its list (otglist.c), any other
 * its page: Shuffle, then its songs (ui_plsongs_screen, below).
 *
 * On-The-Go is its own store since P11 (otg.h): adding to it never
 * touches what plays (⚠️ H3).
 *
 * A row's art box is the playlist's own picture, "<its file name without
 * the extension>.bmp" in /Playlists (pl_pictures()), or else the cover of
 * its first song; its second line is the number of songs. Songs and cover
 * come from the playlist file, read once per playlist, at rest, for the
 * rows in view (pl_look()). Once the wheel rests, the same rows get their
 * length in all and a picture of their first four albums (struct pl_sum):
 * those need the library's whole list of file names, so they are kept in
 * PL_SUMS until the playlist or the library changes.
 *
 * State: the screen arena (P11, screen_stack.h).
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
#include "config.h"
#include <string.h>
#include <stdio.h>
#include <limits.h>
#include "string-extra.h"
#include "file.h"
#include "misc.h"               /* open_utf8, read_line */
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "lang.h"
#include "dir.h"
#include "playlist.h"
#include "logf.h"
#include "ipodui/ipodui.h"
#include "ipodui/theme.h"
#include "ipodui/paint.h"
#include "ipodui/list.h"
#include "ipodui/anim.h"
#include "ipodui/screens/screens.h"
#include "ipodui/screens/holdmenu.h"
#include "settings.h"
#include "ipodui/safefile.h"
#include "ipodui/itdbname.h"
#include "ipodui/sortkey.h"
#include "ipodui/library.h"
#include "ipodui/otg.h"
#include "ipodui/plfolder.h"
#include "ipodui/rowart.h"
#include "tagcache.h"
#include "crc32.h"
#include "ipodui/lib_shuffle.h"
#include "ipodui/npmark.h"

#define PL_MAX      64          /* files listed */
#define PL_BYTES    2048        /* their names */

static int folder;              /* the open one, -1: the list itself */
static char folder_title[PLF_NAME];

struct playlists {
    struct ui_list list;
    int  n;                     /* files */
    short off[PL_MAX];          /* name offsets into names[], sorted */
    char names[PL_BYTES];
    struct pl_look {            /* a file's songs and cover (pl_look()) */
        uint64_t key;           /* art key of the first song, 0: none */
        short    songs;         /* -1: not read yet */
        uint32_t pic;           /* its picture file, by name and time, or 0 */
    } look[PL_MAX];
    int  gen;                   /* lib_generation() of the keys */
    long next_art_poll;         /* tick of the next art builder check */
};
static unsigned char in_folder[PLF_MAX];        /* the lists in each */
static struct playlists *shown; /* the open list (pl_picture_path()) */

/* What a playlist's songs come to (otg_file_sum()), kept on the disk */
#define PL_SUMS       OTG_DIR "/plsums"
#define PL_SUMS_MAGIC 0x31534c50        /* "PLS1" */
#define PL_COVERS     4
struct pl_sum {
    uint32_t sig;               /* the file's (ui_pl_read_dir()), 0: free */
    uint32_t set;               /* its picture's (ROWART_SET_KEY()), or 0:
                                   fewer than two albums */
    uint32_t secs;
    int32_t  songs;             /* -1: not to be read (till the next start) */
    uint64_t key[PL_COVERS];
};
static struct {
    struct {
        uint32_t magic;
        int32_t  commitid;      /* of the library */
        uint32_t next, crc;     /* the one to give up next; over rec[] */
    } h;
    struct pl_sum rec[PL_MAX];
    uint32_t sig[PL_MAX];       /* the open list's files */
    bool loaded, dirty;
    int  sel;                   /* the row chosen ... */
    long at;                    /* ... and when it may be looked at */
} sums;

/* P11 screen arena bound (screen_stack.h) */
_Static_assert(sizeof(struct playlists) <= UI_ARENA_B_PLAYLISTS, "playlists: arena bound");

static bool pl_stale;           /* ui_pl_changed(): re-read on the next
                                   full draw */

static bool page_stale;                 /* ui_pl_changed(), for the page */
static char page_name[MAX_PATH];        /* the file the page is of, or
                                           Rename or Delete (plname.c) */
static char go_to[MAX_PATH];            /* ui_pl_renamed(), or "" */
static int  page_songs;                 /* the open page's (-1: no page) */
static const struct ui_screen_ops ui_plsongs_screen, ui_plmove_screen;
static bool moving;                     /* page_name goes into the folder
                                           that is being named */

static struct playlists *state(struct ui_screen *s)
{
    return s->priv;
}

/* Rows: On-The-Go, the folders, the playlists in none; or a folder's. */
static int first_row(void)
{
    return folder < 0 ? 1 + ui_plf_count() : 0;
}

static bool is_playlist(const char *name)
{
    const char *dot = strrchr(name, '.');
    return name[0] != '.' && dot &&
           (!strcasecmp(dot, ".m3u") || !strcasecmp(dot, ".m3u8"));
}

static bool is_synced(const char *name)
{
    char c[2];
    return itdb_pl_label(name, c, sizeof(c));
}

void ui_pl_label(const char *file, char *buf, size_t len)
{
    char *dot;

    if (itdb_pl_label(file, buf, len))
        return;
    strlcpy(buf, file, len);
    dot = strrchr(buf, '.');
    if (dot)
        *dot = '\0';
}

int ui_pl_read_dir(short *off, char *names, uint32_t *when, uint32_t *sig,
                   int max, int bytes)
{
    static const char * const from[] = { UI_PL_DIR, UI_PL_ITDIR };
    static bool recovered;
    DIR *dir;
    struct dirent *e;
    int n = 0, used = 0, i, j, k;

    if (!recovered)
    {
        /* #91: a cut save was finished from its marker at boot
         * (playlist_init()); a "<name>_temp" left here is stray and goes,
         * never rolled forward (L1); once per boot, before the listing */
        recovered = true;
        safefile_recover_dir(UI_PL_DIR, "_temp", SAFEFILE_PL_INTENT);
    }
    for (k = 0; k < 2; k++)
    {
        dir = opendir(from[k]);
        if (!dir)
            continue;           /* no folder: no playlists */
        while ((e = readdir(dir)) && n < max)
        {
            struct dirinfo info = dir_get_info(dir, e);
            int len = strlen(e->d_name) + 1;

            /* the extension says which folder a name is of */
            if ((info.attribute & ATTR_DIRECTORY) || !is_playlist(e->d_name)
                || is_synced(e->d_name) != (k == 1))
                continue;
            if (used + len > bytes)
            {
                logf("ipodui: playlists: listing full");
                break;
            }
            memcpy(names + used, e->d_name, len);
            if (when)
                when[n] = info.mtime;
            if (sig)
            {
                uint32_t is[2] = { info.mtime, info.size };

                sig[n] = crc_32(is, sizeof(is),
                                crc_32(e->d_name, len, k)) | 1;
            }
            off[n++] = used;
            used += len;
        }
        closedir(dir);
    }

    /* insertion sort: the newest first if 'when' is wanted, then by name,
     * letter case aside (a few dozen names) */
    for (i = 1; i < n; i++)
    {
        short x = off[i];
        uint32_t t = when ? when[i] : 0, g = sig ? sig[i] : 0;

        for (j = i - 1; j >= 0; j--)
        {
            if (when && when[j] != t ? when[j] > t
                : ui_casefold_cmp(names + off[j], names + x) <= 0)
                break;
            off[j + 1] = off[j];
            if (when)
                when[j + 1] = when[j];
            if (sig)
                sig[j + 1] = sig[j];
        }
        off[j + 1] = x;
        if (when)
            when[j + 1] = t;
        if (sig)
            sig[j + 1] = g;
    }
    return n;
}

void ui_pl_changed(void)
{
    pl_stale = true;
    page_stale = true;
}

/* From song 'from' (-1, shuffled: from any), in 'mode' */
static bool pl_start(const char *name, int from, enum np_shuffle mode)
{
    if (playlist_create(is_synced(name) ? UI_PL_ITDIR : UI_PL_DIR, name) < 0 || playlist_amount() <= 0)
    {
        logf("ipodui: playlists: %s empty or unreadable", name);
        return false;
    }
    if (mode == NP_SHUFFLE_SONGS)
        from = playlist_shuffle(current_tick, from);
    playlist_start(MAX(from, 0), 0, 0);
    lib_shuffle_started(mode, mode == NP_SHUFFLE_SONGS);
    ui_show_wps();
    return true;
}

bool ui_pl_play(const char *name)
{
    enum np_shuffle mode = lib_shuffle_lists(false);

    return pl_start(name, mode == NP_SHUFFLE_SONGS ? -1 : 0, mode);
}

static const char *pl_label(int row, void *data, char *buf, size_t len)
{
    struct playlists *p = data;

    row -= first_row();
    if (row < 0)
        return row == -first_row() ? (const char *)str(LANG_IPODUI_ON_THE_GO)
                                   : ui_plf_name(row + ui_plf_count());
    ui_pl_label(p->names + p->off[row], buf, len);
    return buf;
}

static bool pl_chevron(int row, void *data)
{
    (void)row; (void)data;
    return true;
}

/* -- what the songs come to -- */

static void sums_load(void)
{
    int fd;

    if (sums.loaded && sums.h.commitid == tagcache_ui_commitid())
        return;
    if (!sums.loaded && (fd = open(PL_SUMS, O_RDONLY)) >= 0)
    {
        if (read(fd, &sums.h, sizeof(sums.h)) != sizeof(sums.h)
            || read(fd, sums.rec, sizeof(sums.rec)) != sizeof(sums.rec)
            || sums.h.crc != crc_32(sums.rec, sizeof(sums.rec), 0))
            sums.h.magic = 0;
        close(fd);
    }
    sums.loaded = true;
    if (sums.h.magic != PL_SUMS_MAGIC
        || sums.h.commitid != tagcache_ui_commitid())
    {
        memset(&sums.h, 0, sizeof(sums.h));
        memset(sums.rec, 0, sizeof(sums.rec));
        sums.h.magic = PL_SUMS_MAGIC;
        sums.h.commitid = tagcache_ui_commitid();
    }
    for (fd = 0; fd < PL_MAX; fd++)
        if (sums.rec[fd].songs < 0)
            sums.rec[fd].sig = 0;       /* tried again */
}

/* (a file cut short is not read back: its crc) */
static void sums_save(void)
{
    int fd;

    if (!sums.dirty)
        return;
    sums.dirty = false;
    fd = open(PL_SUMS, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return;
    sums.h.crc = crc_32(sums.rec, sizeof(sums.rec), 0);
    write(fd, &sums.h, sizeof(sums.h));
    write(fd, sums.rec, sizeof(sums.rec));
    close(fd);
}

/* Playlist i's, or NULL: not known yet */
static const struct pl_sum *sum_of(int i)
{
    int k;

    for (k = 0; sums.sig[i] && k < PL_MAX; k++)
        if (sums.rec[k].sig == sums.sig[i])
            return sums.rec[k].songs >= 0 ? &sums.rec[k] : NULL;
    return NULL;
}

static bool sum_wanted(int i)
{
    int k;

    for (k = 0; k < PL_MAX; k++)
        if (sums.rec[k].sig == sums.sig[i])
            return false;
    return true;
}

static void sum_make(struct playlists *p, int i)
{
    const char *name = p->names + p->off[i];
    struct pl_sum s;
    int k;

    memset(&s, 0, sizeof(s));
    s.sig = sums.sig[i];
    s.songs = otg_file_sum(is_synced(name) ? UI_PL_ITDIR : UI_PL_DIR, name,
                           &s.secs, s.key, PL_COVERS);
    if (lib_state() != LIB_READY || sums.h.commitid != tagcache_ui_commitid())
        return;                         /* it changed meanwhile */
    if (s.songs == OTG_MAX)
        s.secs = 0;                     /* there may be more of them */
    if (s.key[1])
        s.set = crc_32(s.key, sizeof(s.key), 0) | 1;
    /* a free place, or one of a file that is gone, or any */
    for (k = 0; k < PL_MAX && sums.rec[k].sig; k++)
        ;
    if (k == PL_MAX)
        k = sums.h.next++ % PL_MAX;
    sums.rec[k] = s;
    sums.dirty = sums.dirty || s.songs >= 0;
}

/* The covers of a picture (rowart.h) */
static bool pl_covers(uint64_t key, uint64_t cover[PL_COVERS])
{
    int k;

    for (k = 0; k < PL_MAX; k++)
        if (sums.rec[k].sig && sums.rec[k].set
            && ROWART_SET_KEY(sums.rec[k].set) == key)
        {
            memcpy(cover, sums.rec[k].key, sizeof(sums.rec[k].key));
            return true;
        }
    return false;
}

/* Counts the songs of playlist file 'name' and copies the first one's full
 * path to 'first' ("" if none). -1: unreadable. */
static int pl_scan(const char *name, char *first, size_t len)
{
    const char *dir = is_synced(name) ? UI_PL_ITDIR : UI_PL_DIR;
    char line[MAX_PATH];
    int fd, n = 0;

    first[0] = '\0';
    snprintf(line, sizeof(line), "%s/%s", dir, name);
    fd = open_utf8(line, O_RDONLY);
    if (fd < 0)
        return -1;
    while (n < SHRT_MAX && read_line(fd, line, sizeof(line)) > 0)
    {
        if (line[0] == '#' || line[0] == '\0')
            continue;
        if (n++ == 0)
            snprintf(first, len, "%s%s%s", line[0] == '/' ? "" : dir,
                     line[0] == '/' ? "" : "/", line);
    }
    close(fd);
    return n;
}

/* A playlist file's name without the extension (".it.m3u8" is one). */
static int pl_stem(const char *file)
{
    int len = strlen(file), it = sizeof(ITDB_PL_EXT) - 1;

    return is_synced(file) && len > it ? len - it
                                       : strrchr(file, '.') - file;
}

/* The playlists' own pictures: one pass over /Playlists. A picture copied
 * over an old one has another time, so another key. */
static void pl_pictures(struct playlists *p)
{
    DIR *dir = opendir(UI_PL_DIR);
    struct dirent *e;
    int i;

    if (!dir)
        return;
    while ((e = readdir(dir)))
    {
        const char *dot = strrchr(e->d_name, '.');
        uint32_t when;

        if (e->d_name[0] == '.' || !dot || strcasecmp(dot, ".bmp"))
            continue;
        when = dir_get_info(dir, e).mtime;
        for (i = 0; i < p->n; i++)
        {
            const char *name = p->names + p->off[i];
            int len = pl_stem(name);

            if (len == dot - e->d_name
                && !strncasecmp(name, e->d_name, len))
                p->look[i].pic = crc_32(name, strlen(name), when) | 1;
        }
    }
    closedir(dir);
}

static bool pl_picture_path(uint64_t key, char *buf, size_t len)
{
    int i;

    for (i = 0; shown && i < shown->n; i++)
    {
        const char *name = shown->names + shown->off[i];

        if (shown->look[i].pic && ROWART_FILE_KEY(shown->look[i].pic) == key)
            return snprintf(buf, len, UI_PL_DIR "/%.*s.bmp", pl_stem(name),
                            name) < (int)len;
    }
    return false;
}

/* Reads playlist i, a small file, and its first song's place in the
 * library. False: it was read before. */
static bool look_at(struct playlists *p, int i)
{
    struct pl_look *l = &p->look[i];
    const struct pl_sum *s = sum_of(i);
    struct tagcache_search tcs;
    char first[MAX_PATH];

    if (l->songs >= 0)
        return false;
    if (s && s->songs < OTG_MAX)
    {
        l->songs = s->songs;
        l->key = l->pic ? ROWART_FILE_KEY(l->pic) : s->key[0];
        return true;
    }
    l->key = 0;
    l->songs = MAX(pl_scan(p->names + p->off[i], first, sizeof(first)), 0);
    if (l->pic)
        l->key = ROWART_FILE_KEY(l->pic);
    else if (first[0] && tagcache_find_index(&tcs, first))
    {
        l->key = lib_track_art_key(tcs.idx_id);
        tagcache_search_finish(&tcs);
    }
    return true;
}

/* Reads one playlist in view that was not read yet (a small file, and the
 * song's place in the library), then, when the wheel has been still for a
 * moment, what one's songs come to. Returns true while there may be more. */
static bool pl_look(struct playlists *p)
{
    int i, y, h, end = p->list.top + ui_theme->list_rows_art;
    int first = first_row();

    if (ui_list_gliding(&p->list) || ui_anim_active()
        || lib_state() != LIB_READY)
        return false;
    if (p->gen != lib_generation())
    {
        p->gen = lib_generation();
        for (i = 0; i < p->n; i++)
            p->look[i].songs = -1;
    }
    sums_load();                        /* (or forgets another library's) */
    if (sums.sel != p->list.selected)
    {
        sums.sel = p->list.selected;
        sums.at = current_tick + HZ / 2;
    }
    for (i = MAX(p->list.top, first); i <= end && i < first + p->n; i++)
        if (look_at(p, i - first))
        {
            if (ui_list_row_band(&p->list, i, &y, &h))
                ui_invalidate_band(y, h);
            return true;
        }
    if (TIME_BEFORE(current_tick, sums.at))
        return false;
    for (i = MAX(p->list.top, first); i <= end && i < first + p->n; i++)
        if (sum_wanted(i - first))
        {
            sum_make(p, i - first);
            if (ui_list_row_band(&p->list, i, &y, &h))
                ui_invalidate_band(y, h);
            sums.at = current_tick + HZ / 10;   /* the keys first */
            return false;
        }
    return false;
}

const char *ui_songs_label(int n, uint32_t secs, char *buf, size_t len)
{
    char c[32], t[24];

    if (n == 1)
        strlcpy(c, str(LANG_IPODUI_ONE_SONG), sizeof(c));
    else
        snprintf(c, sizeof(c), str(LANG_IPODUI_N_SONGS), n);
    if (secs >= 3600)
        snprintf(t, sizeof(t), str(LANG_IPODUI_HOURS_MIN),
                 (int)(secs / 3600), (int)(secs / 60 % 60));
    else
        snprintf(t, sizeof(t), str(LANG_IPODUI_MINUTES),
                 (int)((secs + 59) / 60));
    snprintf(buf, len, secs ? "%s \xc2\xb7 %s" : "%s", c, t);
    return buf;
}

static const char *pl_sublabel(int row, void *data, char *buf, size_t len)
{
    struct playlists *p = data;
    int i = row - first_row();
    int n = i >= 0 ? p->look[i].songs : otg_count();
    const struct pl_sum *s = i < 0 ? NULL : sum_of(i);

    if (i < 0 && row > 0)
    {
        snprintf(buf, len, str(LANG_IPODUI_PL_COUNT), in_folder[row - 1]);
        return buf;
    }
    return n < 0 ? NULL : ui_songs_label(n, s ? s->secs : 0, buf, len);
}

/* Playlist i's box: its own picture, its albums', or its first song's */
static bool pl_box(struct playlists *p, int i, int size, bool fetch)
{
    const struct pl_sum *s = sum_of(i);
    uint64_t set;
    bool known;

    if (s && s->set && !p->look[i].pic)
    {
        set = ROWART_SET_KEY(s->set);
        known = fetch ? ui_rowart_prefetch(set) : ui_rowart_known(set) >= 0;
        if (ui_rowart_known(set) == 1)
            return ui_rowart_draw(set, UI_GLYPH_NOTE, 0, 0, size, false);
        /* (not all of them are made yet) */
        return ui_rowart_draw(p->look[i].key, UI_GLYPH_NOTE, 0, 0, size,
                              fetch) && known;
    }
    return ui_rowart_draw(p->look[i].key, UI_GLYPH_NOTE, 0, 0, size, fetch);
}

static bool pl_thumb(int row, void *data, int size, bool fetch)
{
    struct playlists *p = data;
    int i = row - first_row();

    if (i < 0 && row > 0)
    {
        int w = size * 5 / 8, h = size * 7 / 16;
        int x = (size - w) / 2, y = (size - h) / 2 + size / 24;

        /* a folder in the selection's colour, its front lighter */
        lcd_set_foreground(ui_theme->list_sep);
        lcd_fillrect(0, 0, size, size);
        lcd_set_foreground(ui_paint_blend(ui_theme->sel_bg,
                                          LCD_RGBPACK(0, 0, 0), 4));
        lcd_fillrect(x, y - size / 12, w * 2 / 5, size / 12);
        lcd_fillrect(x, y, w, h);
        lcd_set_foreground(ui_theme->sel_bg);
        lcd_fillrect(x, y + size / 12, w, h - size / 12);
        return true;
    }
    return i >= 0 ? pl_box(p, i, size, fetch)
                  : ui_rowart_draw(0, UI_GLYPH_NOTE, 0, 0, size, fetch);
}

/* -- for Album Flow over this list (coverflow.c) -- */

int ui_pl_flow_count(void) { return shown ? shown->n : 0; }

uint64_t ui_pl_flow_key(int i, char *path, size_t len)
{
    uint64_t key;

    path[0] = '\0';
    if (!shown || i < 0 || i >= shown->n)
        return 0;
    look_at(shown, i);
    key = shown->look[i].key;
    if (ROWART_IS_FILE(key) && !pl_picture_path(key, path, len))
        path[0] = '\0';
    return key;
}

const char *ui_pl_flow_name(int i)
{
    return shown && i >= 0 && i < shown->n ? shown->names + shown->off[i]
                                           : "";
}

int ui_pl_flow_songs(int i)
{
    return shown && i >= 0 && i < shown->n ? shown->look[i].songs : -1;
}

/* Back in the list at the playlist left in the flow */
void ui_pl_flow_left(int i)
{
    if (!shown || i < 0 || i >= shown->n)
        return;
    shown->list.selected = i + first_row();
    ui_list_set_count(&shown->list, shown->n + first_row());  /* keeps it visible */
}

static void pl_read(struct playlists *p)
{
    uint32_t when[PL_MAX];
    int i, k, n;

    p->n = ui_pl_read_dir(p->off, p->names,
                          global_settings.ipodui_pl_order == UI_PL_BY_NEWEST
                          ? when : NULL, sums.sig, PL_MAX, PL_BYTES);
    memset(in_folder, 0, sizeof(in_folder));
    for (i = n = 0; i < p->n; i++)      /* this folder's, or those in none */
    {
        k = ui_plf_of(p->names + p->off[i]);
        if (k >= 0)
            in_folder[k]++;
        if (k != folder)
            continue;
        p->off[n] = p->off[i];
        sums.sig[n++] = sums.sig[i];
    }
    p->n = n;
    for (i = 0; i < PL_MAX; i++)
    {
        p->look[i].key = 0;
        p->look[i].songs = -1;
        p->look[i].pic = 0;
    }
    pl_pictures(p);
    if (lib_state() != LIB_READY)
        return;
    sums_load();
    for (i = 0; i < p->n; i++)          /* what is known, from RAM */
        if (sum_of(i))
            look_at(p, i);
}

/* A row's playlist, -1: it is none */
static int pl_row(const struct playlists *p, int row)
{
    int i = row - first_row();

    return i >= 0 && i < p->n ? i : -1;
}

/* Into folder k, or (-1) back out of it: the same list with other rows */
static void pl_goto(struct playlists *p, int k)
{
    struct ui_screen *s = ui_top();
    int back = k < 0 ? folder + 1 : 0;

    folder = k;
    strlcpy(folder_title, ui_plf_name(k), sizeof(folder_title));
    p->list.top = 0;
    pl_read(p);
    sums.sel = -1;
    p->list.selected = back;
    ui_list_set_count(&p->list, p->n + first_row());
    if (s && s->priv == p)
        s->title = k < 0 ? (const char *)str(LANG_PLAYLISTS) : folder_title;
    UPDATE_TRACE("playlists folder=%d n=%d", k, p->n);
    ui_invalidate(UI_DIRTY_ALL);
}

/* The files again: a list was saved, or the order changed. The row chosen
 * stays on its playlist. */
static void pl_again(struct playlists *p)
{
    char name[MAX_PATH];
    int i, sel = p->list.selected;

    pl_stale = false;
    name[0] = '\0';
    if (go_to[0])
        strlcpy(name, go_to, sizeof(name));
    else if (pl_row(p, sel) >= 0)
        strlcpy(name, p->names + p->off[pl_row(p, sel)], sizeof(name));
    go_to[0] = '\0';
    pl_read(p);
    for (i = 0; name[0] && i < p->n; i++)
        if (!strcmp(name, p->names + p->off[i]))
            p->list.selected = i + first_row();
    ui_list_set_count(&p->list, p->n + first_row());    /* keeps it visible */
}

void ui_pl_flow_open(void)
{
    if (!shown)
        return;
    if (pl_stale)
        pl_again(shown);
    if (pl_row(shown, shown->list.selected) >= 0)
        ui_push(&ui_plflow_screen,
                (void *)(intptr_t)pl_row(shown, shown->list.selected));
}

void ui_pl_edit_open(bool del)
{
    int i = shown ? pl_row(shown, shown->list.selected) : -1;

    if (i < 0)
        return;
    strlcpy(page_name, shown->names + shown->off[i], sizeof(page_name));
    if (!is_synced(page_name))
    {
        if (del)
            ui_push(&ui_pldel_screen, page_name);
        else
            ui_plname_open(UI_NAME_PL, page_name, -1);
    }
}

void ui_pl_folder_act(int item)
{
    int row = shown ? shown->list.selected : 0;
    int k = folder >= 0 ? folder : row - 1, i = shown ? pl_row(shown, row) : -1;

    if (!shown)
        return;
    switch (item)
    {
    case UI_HOLD_NEW_PL:
        ui_plname_open(UI_NAME_NEW_PL, "", folder);
        break;
    case UI_HOLD_NEW_FOLDER:
        moving = false;
        ui_plname_open(UI_NAME_NEW_FOLDER, "", -1);
        break;
    case UI_HOLD_RENAME_FOLDER:
        ui_plname_open(UI_NAME_FOLDER, ui_plf_name(k), k);
        break;
    case UI_HOLD_DELETE_FOLDER:         /* its playlists stay */
        ui_plf_delete(k);
        pl_goto(shown, -1);
        break;
    case UI_HOLD_MOVE_FOLDER:
        if (i < 0)
            break;
        strlcpy(page_name, shown->names + shown->off[i], sizeof(page_name));
        ui_push(&ui_plmove_screen, NULL);
        break;
    }
}

void ui_pl_named(int what, const char *name, int k)
{
    if (what == UI_NAME_NEW_PL && k >= 0)
        ui_plf_move(name, k);
    if (folder >= 0 && what == UI_NAME_FOLDER)
    {
        folder = k;                     /* the open one: a new place */
        strlcpy(folder_title, ui_plf_name(k), sizeof(folder_title));
    }
    else if (what == UI_NAME_NEW_FOLDER && folder >= k)
        folder++;
    if (what == UI_NAME_PL || what == UI_NAME_NEW_PL)
        ui_pl_renamed(name);
    else
        ui_pl_changed();
    if (what == UI_NAME_NEW_FOLDER && page_name[0] && moving)
        ui_plf_move(page_name, k);
    moving = false;
}

void ui_pl_renamed(const char *name)
{
    strlcpy(go_to, name, sizeof(go_to));
    ui_pl_changed();
}

int ui_pl_song_remove(int pos)
{
    int rc = -1;

    if (page_songs > 0 && !is_synced(page_name))
        rc = otg_file_remove(page_name, pos, page_songs);
    ui_pl_changed();                    /* or else it is another file now */
    return rc;
}

static int pl_enter(struct ui_screen *s, const void *arg)
{
    const struct ui_theme *t = ui_theme;
    struct playlists *p = ui_screen_alloc(s, sizeof(struct playlists));
    struct viewport vp;
    struct ui_row_style st;

    if (!p)
    {
        logf("ipodui: playlists: no memory");
        return -1;
    }
    s->title = arg;
    pl_stale = false;
    moving = false;
    folder = -1;
    go_to[0] = '\0';
    pl_read(p);
    p->gen = lib_generation();
    shown = p;
    ui_rowart_set_files(pl_picture_path);
    ui_rowart_set_sets(pl_covers);
    sums.sel = -1;

    memset(&vp, 0, sizeof(vp));
    vp.y = t->header_h;
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT - t->header_h;
    ui_list_init(&p->list, &vp, p->n + first_row(), pl_label, p);
    memset(&st, 0, sizeof(st));
    st.rows = t->list_rows_art;
    st.thumb = t->art_box;
    st.text_x = t->art_text_x;
    st.flags = UI_ROW_TWO_LINE | UI_ROW_SEP;
    ui_list_set_style(&p->list, &st);
    p->list.get_sublabel = pl_sublabel;
    p->list.draw_thumb = pl_thumb;
    p->list.has_chevron = pl_chevron;
    return 0;
}

static void pl_leave(struct ui_screen *s)
{
    ui_rowart_set_files(NULL);
    ui_rowart_set_sets(NULL);
    sums_save();
    shown = NULL;
    ui_screen_free(s);
}

static void pl_draw(struct ui_screen *s, unsigned dirty)
{
    struct playlists *p = state(s);
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX];

    if (dirty & UI_DIRTY_BODY)
    {
        if (pl_stale)           /* On-The-Go's Save Playlist, Sort By */
            pl_again(p);
        ui_list_draw(&p->list, p->list.vp.y, p->list.vp.height);
    }
    else if (dirty & UI_DIRTY_BAND)
    {
        int i, n = ui_dirty_bands(y, h);
        for (i = 0; i < n; i++)
            ui_list_draw(&p->list, y[i], h[i]);
    }
}

static int pl_tick(struct ui_screen *s)
{
    struct playlists *p = state(s);
    int wait = ui_list_tick(&p->list);  /* the art fill may yield: pinned */

    if (wait == UI_TICK_ANIM)
        return wait;
    if (pl_look(p))
        return 1;                       /* the next one: the next pass */
    /* the art builder made progress: a glyph's row may have art now */
    if (!TIME_BEFORE(current_tick, p->next_art_poll))
    {
        p->next_art_poll = current_tick + HZ;
        if (ui_rowart_poll())
            ui_invalidate_band(p->list.vp.y, p->list.vp.height);
    }
    return wait;
}

static enum ui_result pl_input(struct ui_screen *s, const struct ui_input *in)
{
    struct playlists *p = state(s);
    char name[MAX_PATH];
    int y[2], h[2], i, n;

    switch (in->key)
    {
        case UI_KEY_WHEEL:
            n = ui_list_move(&p->list, in->wheel_steps, y, h);
            for (i = 0; i < n; i++)
                ui_invalidate_band(y[i], h[i]);
            return UI_HANDLED;

        case UI_KEY_GO:                 /* the hold menu at Sort By */
        case UI_KEY_SELECT:
            /* a hold: the covers side by side, or another order */
            if (in->key == UI_KEY_GO || (in->long_press && !in->release))
            {
                struct ui_hold_arg a;

                memset(&a, 0, sizeof(a));
                a.ctx = UI_HOLD_PLAYLIST;
                a.view = -1;
                a.idx = pl_row(p, p->list.selected);
                a.otg_pos = (a.idx >= 0 ? UI_PLH_PLAYLIST : 0)
                            | (folder < 0 && a.idx < 0 && p->list.selected > 0
                               ? UI_PLH_FOLDER : 0);
                a.sort = UI_SORT_PLAYLISTS;
                a.to_sort = in->key == UI_KEY_GO;
                a.own_pl = a.idx >= 0
                           && !is_synced(p->names + p->off[a.idx]);
                ui_hold_push(&a);
            }
            if (!in->release || in->long_press)
                return UI_HANDLED;
            i = pl_row(p, p->list.selected);
            if (i < 0 && folder < 0 && p->list.selected == 0)
                ui_push(&ui_otg_screen, str(LANG_IPODUI_ON_THE_GO));
            else if (i < 0 && folder < 0)
                pl_goto(p, p->list.selected - 1);
            else if (i >= 0)
            {
                /* copy out: opening it allocates and yields */
                strlcpy(name, p->names + p->off[i], sizeof(name));
                strlcpy(page_name, name, sizeof(page_name));
                ui_push(&ui_plsongs_screen, NULL);
            }
            return UI_HANDLED;

        case UI_KEY_MENU:               /* out of a folder first */
            if (folder < 0)
                return UI_IGNORED;
            if (in->release && !in->long_press)
                pl_goto(p, -1);
            return in->long_press ? UI_IGNORED : UI_HANDLED;

        default:
            return UI_IGNORED;
    }
}

const struct ui_screen_ops ui_playlists_screen = {
    .name    = "playlists",
    .enter   = pl_enter,
    .leave   = pl_leave,
    .draw    = pl_draw,
    .input   = pl_input,
    .timeout = NULL,
    .tick    = pl_tick,
};

/* -- a playlist's page: Shuffle, with its picture and length, and its songs */

struct plsongs {
    struct ui_list list;
    int  view, n, gen;          /* LIB_OTG view, its songs, of which library */
    long secs;
    int at;                     /* its place in the list below, or -1 */
    char title[64];
    struct ui_npmark_now np;
    long next_art_poll;
};
_Static_assert(sizeof(struct plsongs) <= UI_ARENA_B_PLSONGS,
               "playlist songs: arena bound");

static const char *ps_label(int row, void *data, char *buf, size_t len)
{
    const struct plsongs *p = data;

    return row == 0 ? (const char *)str(LANG_SHUFFLE)
                    : lib_label(p->view, row - 1, buf, len);
}

static const char *ps_sublabel(int row, void *data, char *buf, size_t len)
{
    const struct plsongs *p = data;
    const char *s;

    if (row > 0)
    {
        s = lib_sublabel(p->view, row - 1, buf, len);
        return !s ? NULL : s[0] ? s
                         : (const char *)str(LANG_IPODUI_UNKNOWN_ARTIST);
    }
    return ui_songs_label(p->n, p->secs, buf, len);
}

static bool ps_thumb(int row, void *data, int size, bool fetch)
{
    const struct plsongs *p = data;

    if (row == 0 && shown && p->at >= 0 && p->at < shown->n)
        return pl_box(shown, p->at, size, fetch);
    return ui_rowart_draw(row == 0 ? 0 : lib_track_art_key(lib_id(p->view, row - 1)),
                          UI_GLYPH_NOTE, 0, 0, size, fetch);
}

static bool ps_mark(int row, void *data)
{
    const struct plsongs *p = data;

    return row > 0 && p->np.tc > 0 && lib_id(p->view, row - 1) == p->np.tc - 1;
}

static int ps_unplayable(int row, void *data)
{
    const struct plsongs *p = data;

    return row > 0 ? lib_row_unplayable(p->view, row - 1) : 0;
}

static void ps_open(struct plsongs *p)
{
    int i;

    if (p->view > 0)
        lib_close(p->view);
    page_stale = false;
    p->gen = lib_generation();
    p->view = otg_open_file(is_synced(page_name) ? UI_PL_ITDIR : UI_PL_DIR,
                            page_name);
    p->n = p->view > 0 ? MAX(lib_count(p->view), 0) : 0;
    page_songs = p->n;
    p->secs = 0;
    p->at = -1;
    for (i = 0; i < p->n; i++)
    {
        int id = lib_id(p->view, i);
        const int32_t *s = id >= 0 ? tagcache_ui_seeks(id, NULL) : NULL;

        if (s)
            p->secs += s[tag_length] / 1000;
    }
    for (i = 0; shown && i < shown->n; i++)
        if (!strcmp(shown->names + shown->off[i], page_name))
        {
            look_at(shown, i);
            p->at = i;
        }
    ui_list_set_count(&p->list, p->n + 1);
}

static int ps_enter(struct ui_screen *s, const void *arg)
{
    const struct ui_theme *t = ui_theme;
    struct plsongs *p = ui_screen_alloc(s, sizeof(struct plsongs));
    struct ui_row_style st;
    struct viewport vp;

    (void)arg;
    if (!p)
        return -1;
    ui_pl_label(page_name, p->title, sizeof(p->title));
    s->title = p->title;
    memset(&vp, 0, sizeof(vp));
    vp.y = t->header_h;
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT - t->header_h;
    ui_list_init(&p->list, &vp, 1, ps_label, p);
    memset(&st, 0, sizeof(st));
    st.rows = t->list_rows_art;
    st.thumb = t->art_box;
    st.text_x = t->art_text_x;
    st.flags = UI_ROW_TWO_LINE | UI_ROW_SEP;
    ui_list_set_style(&p->list, &st);
    p->list.get_sublabel = ps_sublabel;
    p->list.draw_thumb = ps_thumb;
    p->list.has_mark = ps_mark;
    p->list.unplayable = ps_unplayable;
    ui_npmark_get(&p->np, UI_NPMARK_TC);
    ps_open(p);
    return 0;
}

static void ps_leave(struct ui_screen *s)
{
    struct plsongs *p = s->priv;

    if (p->view > 0)
        lib_close(p->view);
    ui_screen_free(s);
}

static void ps_draw(struct ui_screen *s, unsigned dirty)
{
    struct plsongs *p = s->priv;
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX], i, n;

    if (dirty & UI_DIRTY_BODY)
        ui_list_draw(&p->list, p->list.vp.y, p->list.vp.height);
    else if (dirty & UI_DIRTY_BAND)
        for (i = 0, n = ui_dirty_bands(y, h); i < n; i++)
            ui_list_draw(&p->list, y[i], h[i]);
    lib_trace_frame();
}

static int ps_tick(struct ui_screen *s)
{
    struct plsongs *p = s->priv;
    int wait = ui_list_tick(&p->list);

    if (wait == UI_TICK_ANIM)
        return wait;
    if ((page_stale || p->gen != lib_generation())
        && lib_state() == LIB_READY)
    {
        ps_open(p);                     /* another library, or songs added */
        ui_invalidate(UI_DIRTY_BODY);
        return 1;
    }
    ui_npmark_sync(&p->list, &p->np, UI_NPMARK_TC);
    if (!TIME_BEFORE(current_tick, p->next_art_poll))
    {
        p->next_art_poll = current_tick + HZ;
        if (ui_rowart_poll())
            ui_invalidate_band(p->list.vp.y, p->list.vp.height);
    }
    return wait;
}

static void ps_select(struct plsongs *p)
{
    uint32_t key = ui_npmark_key(page_name, strlen(page_name));
    int row = p->list.selected;

    if (p->n == 0)
        return;
    if (row == 0)
    {
        if (pl_start(page_name, -1, NP_SHUFFLE_SONGS))
            ui_npmark_origin(key);
        return;
    }
    if (ui_noplay_row(p->view, row - 1)
        || ui_npmark_continue(&p->list, &p->np, UI_NPMARK_TC, key, -1))
        return;
    if (pl_start(page_name, row - 1, lib_shuffle_lists(false)))
        ui_npmark_origin(key);
}

static enum ui_result ps_input(struct ui_screen *s, const struct ui_input *in)
{
    struct plsongs *p = s->priv;
    struct ui_hold_arg a;
    int y[2], h[2], i, n, id;

    switch (in->key)
    {
    case UI_KEY_WHEEL:
        n = ui_list_move(&p->list, in->wheel_steps, y, h);
        for (i = 0; i < n; i++)
            ui_invalidate_band(y[i], h[i]);
        return UI_HANDLED;

    case UI_KEY_SELECT:
        i = p->list.selected - 1;
        if (in->release && !in->long_press)
            ps_select(p);
        else if (in->long_press && !in->release && i >= 0 && i < p->n
                 && ((id = lib_id(p->view, i)) >= 0
                     || !is_synced(page_name))
                 && p->gen == lib_generation())
        {
            memset(&a, 0, sizeof(a));
            a.ctx = UI_HOLD_SONG;
            a.view = p->view;
            a.idx = i;
            a.tc_idx = MAX(id, -1) + 1; /* 0: gone, it can be removed */
            a.db_gen = ui_hold_db_gen();
            a.own_pl = !is_synced(page_name);
            ui_hold_push(&a);
        }
        return UI_HANDLED;

    default:
        return UI_IGNORED;
    }
}

static const struct ui_screen_ops ui_plsongs_screen = {
    .name    = "playlist",
    .enter   = ps_enter,
    .leave   = ps_leave,
    .draw    = ps_draw,
    .input   = ps_input,
    .timeout = NULL,
    .tick    = ps_tick,
};

/* -- Add to Playlist: a new one, or one of /Playlists (a synced one is
 *    iTunes'; an .m3u is not in UTF-8) */

static struct {
    int   view, idx, gen, n;
    long  tc_idx;
    short off[PL_MAX];
    char  names[PL_BYTES];
} add;
static const struct ui_screen_ops ui_pladd_screen;

void ui_pl_add_open(int view, int idx, long tc_idx, int gen)
{
    add.view = view;
    add.idx = idx;
    add.tc_idx = tc_idx;
    add.gen = gen;
    ui_push(&ui_pladd_screen, NULL);
}

static const char *pa_label(int row, void *data, char *buf, size_t len)
{
    (void)data;
    if (row == 0)
        return str(LANG_IPODUI_NEW_PLAYLIST);
    ui_pl_label(add.names + add.off[row - 1], buf, len);
    return buf;
}

static int pa_enter(struct ui_screen *s, const void *arg)
{
    struct ui_list *l = ui_screen_alloc(s, sizeof(struct ui_list));
    struct viewport vp;
    int i, n;

    (void)arg;
    if (!l)
        return -1;
    s->title = str(LANG_IPODUI_ADD_TO_PL);
    n = ui_pl_read_dir(add.off, add.names, NULL, NULL, PL_MAX, PL_BYTES);
    for (i = add.n = 0; i < n; i++)
    {
        const char *name = add.names + add.off[i];

        if (!is_synced(name) && !strcasecmp(strrchr(name, '.'), ".m3u8"))
            add.off[add.n++] = add.off[i];
    }
    memset(&vp, 0, sizeof(vp));
    vp.y = ui_theme->header_h;
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT - vp.y;
    ui_list_init(l, &vp, add.n + 1, pa_label, NULL);
    return 0;
}

static void pa_leave(struct ui_screen *s)
{
    ui_screen_free(s);
}

static void pa_draw(struct ui_screen *s, unsigned dirty)
{
    struct ui_list *l = s->priv;
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX], i, n;

    if (dirty & UI_DIRTY_BODY)
        ui_list_draw(l, l->vp.y, l->vp.height);
    else if (dirty & UI_DIRTY_BAND)
        for (i = 0, n = ui_dirty_bands(y, h); i < n; i++)
            ui_list_draw(l, y[i], h[i]);
}

static int pa_tick(struct ui_screen *s)
{
    return ui_list_tick(s->priv);
}

static enum ui_result pa_input(struct ui_screen *s, const struct ui_input *in)
{
    struct ui_list *l = s->priv;
    int y[2], h[2], i, n;

    if (in->key == UI_KEY_WHEEL)
    {
        n = ui_list_move(l, in->wheel_steps, y, h);
        for (i = 0; i < n; i++)
            ui_invalidate_band(y[i], h[i]);
        return UI_HANDLED;
    }
    if (in->key != UI_KEY_SELECT)
        return UI_IGNORED;
    if (!in->release || in->long_press)
        return UI_HANDLED;
    if (ui_list_gliding(l))             /* the strip is borrowed below */
        ui_list_draw(l, l->vp.y, l->vp.height);
    if (add.gen == ui_hold_db_gen())
    {
        i = l->selected;
        otg_add_to(i ? add.names + add.off[i - 1] : NULL, add.view, add.idx,
                   add.tc_idx);
        ui_pl_changed();
    }
    return UI_POP;
}

static const struct ui_screen_ops ui_pladd_screen = {
    .name    = "playlist-add",
    .enter   = pa_enter,
    .leave   = pa_leave,
    .draw    = pa_draw,
    .input   = pa_input,
    .timeout = NULL,
    .tick    = pa_tick,
};

/* -- Move to Folder: none, one of them, or a new one */

static const char *pm_label(int row, void *data, char *buf, size_t len)
{
    (void)data; (void)buf; (void)len;
    if (row == 0)
        return str(LANG_IPODUI_NO_FOLDER);
    return row <= ui_plf_count() ? ui_plf_name(row - 1)
                                 : (const char *)str(LANG_IPODUI_NEW_FOLDER);
}

static int pm_enter(struct ui_screen *s, const void *arg)
{
    struct ui_list *l = ui_screen_alloc(s, sizeof(struct ui_list));
    struct viewport vp;

    (void)arg;
    if (!l)
        return -1;
    s->title = str(LANG_IPODUI_MOVE_FOLDER);
    memset(&vp, 0, sizeof(vp));
    vp.y = ui_theme->header_h;
    vp.width = LCD_WIDTH;
    vp.height = LCD_HEIGHT - vp.y;
    ui_list_init(l, &vp, ui_plf_count() + 2, pm_label, NULL);
    l->selected = ui_plf_of(page_name) + 1;
    ui_list_set_count(l, ui_plf_count() + 2);
    return 0;
}

static enum ui_result pm_input(struct ui_screen *s, const struct ui_input *in)
{
    struct ui_list *l = s->priv;
    int row = l->selected;

    if (in->key != UI_KEY_SELECT)
        return pa_input(s, in);         /* the wheel */
    if (!in->release || in->long_press)
        return UI_HANDLED;
    if (row <= ui_plf_count())
    {
        ui_plf_move(page_name, row - 1);
        ui_pl_changed();
        return UI_POP;
    }
    ui_pop();                           /* l is gone: the list is on top */
    moving = true;
    ui_plname_open(UI_NAME_NEW_FOLDER, "", -1);
    return UI_HANDLED;
}

static const struct ui_screen_ops ui_plmove_screen = {
    .name    = "playlist-move",
    .enter   = pm_enter,
    .leave   = pa_leave,
    .draw    = pa_draw,
    .input   = pm_input,
    .timeout = NULL,
    .tick    = pa_tick,
};
