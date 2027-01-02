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
 * iPod UI shell: library screens (browse, audiobooks, playlists)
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
#ifndef _IPODUI_SCREENS_H_
#define _IPODUI_SCREENS_H_

#include <stdbool.h>
#include "ipodui/library.h"
#include "ipodui/screen_stack.h"

/* First row of a browse list that stands for the whole list's children */
enum ui_browse_all {
    UI_ALL_NONE = 0,
    UI_ALL_SONGS,               /* "All Songs": the songs of every row */
    UI_ALL_ALBUMS,              /* "All Albums": the albums of every row */
    UI_ALL_VIDEOS,              /* "All": every artist's music videos */
};

/* What a browse screen shows. Passed to ui_push(&ui_browse_screen, arg);
 * copied by enter(), so it may live on the caller's stack. */
struct ui_browse_arg {
    const char *title;          /* header title (copied) */
    enum lib_cat cat;
    struct lib_filter f;
    enum ui_browse_all all;
    bool progress;              /* unused since P11 dropped the episode
                                   progress bar (⚠️ P1); kept so the menu
                                   tables' initialisers stay valid */
};

extern const struct ui_screen_ops ui_browse_screen;    /* arg: ui_browse_arg */
extern const struct ui_screen_ops ui_playlists_screen; /* arg: title */
/* Quick Menu (SELECT and MENU together), over screen 's' */
struct ui_screen;
void ui_quick_open(const struct ui_screen *s);
/* tips.c: Settings > Button Shortcuts, and the tour on the first start */
void ui_tips_list(void);
void ui_tips_boot(void);
extern const struct ui_screen_ops ui_mixes_screen;  /* Smart Mixes */
extern const struct ui_screen_ops ui_mixsongs_screen;   /* ... one's songs */
extern const struct ui_screen_ops ui_history_screen;    /* Listening History */
/* Photos (photos.c): the albums, one's thumbnails, a photo */
extern const struct ui_screen_ops ui_photos_screen;
extern const struct ui_screen_ops ui_photogrid_screen;
extern const struct ui_screen_ops ui_photo_screen;
bool ui_photos_any(void);       /* some were synced (remembered) */
void ui_photos_forget(void);    /* a computer had the disk */
bool ui_photos_pane_part(void); /* reads a part of the menu panel's picture
                                   into RAM; true while there is more */
/* Smart playlists (smart.c); arg: the playlist's number + 1 as a pointer,
 * or NULL for a new one */
extern const struct ui_screen_ops ui_smart_screen;
struct lib_smart;
/* The playlists of the list below Album Flow (playlists.c), 0-based;
 * ui_plflow_screen's arg is one of them. ui_pl_flow_key()
 * may read the playlist; path: its own picture's file, or "" */
int  ui_pl_flow_count(void);
uint64_t ui_pl_flow_key(int i, char *path, size_t len);
const char *ui_pl_flow_name(int i);     /* the file's name */
int  ui_pl_flow_songs(int i);
void ui_pl_flow_left(int i);
#define UI_SMART_MAX 8
int  ui_smart_count(void);
int  ui_smart_changes(void);            /* counts the changes to them */
const struct lib_smart *ui_smart_get(int i);
const char *ui_smart_name(const struct lib_smart *m, char *buf, size_t len);
extern const struct ui_screen_ops ui_coverflow_screen;
extern const struct ui_screen_ops ui_plflow_screen;
/* about.c (P11, U2b; the stub.c one before it), .name "about"; devmode
 * arms on this pointer (docs/phase8a-brief.md Revision 1 M6; hook H3
 * points the About row here) */
extern const struct ui_screen_ops ui_about_screen;     /* arg: ignored */

/* audiobooks.c: the Audiobooks / Podcasts lists (browse screens; shows
 * and episodes carry the unplayed dot) */
extern struct ui_browse_arg ui_audiobooks_arg;   /* titles: labels_init() */
extern struct ui_browse_arg ui_podcasts_arg;
/* A book's page (Resume + entries, Phase 6): arg ui_book_page_arg, copied
 * by enter(). enter() fails (the push returns < 0) when the book has no
 * page (ab_page_open() < 0): the caller then plays the book itself. */
struct ui_book_page_arg {
    int view, idx;              /* the LIB_AUDIOBOOKS row */
    const char *title;          /* header title (copied) */
};
extern const struct ui_screen_ops ui_book_page_screen;

/* P11 screens (docs/phase11-brief.md section 4.8):
 *  U1:  ui_search_screen (screens/search.c; arg: the header title, NULL
 *       for "Search"), ui_otg_screen (otglist.c; arg: the header title,
 *       NULL for "On-The-Go")
 *  U2a: ui_checklist_screen (checklist.c)
 *  U2b: ui_datetime_menu_screen (datetime.c), ui_brightness_screen,
 *       ui_legal_screen, ui_reset_screen, ui_language_screen, ui_eq_screen
 *       (brightness.c, legal.c, reset.c, language.c, eq.c)
 * Elsewhere: ui_hold_screen (holdmenu.h), ui_vlimit_screen (vlimit.h),
 * ui_sys_charging_screen (sysscreen.h); ui_about_screen above (about.c). */
extern const struct ui_screen_ops ui_search_screen, ui_otg_screen,
    ui_checklist_screen, ui_datetime_menu_screen, ui_brightness_screen,
    ui_legal_screen, ui_reset_screen, ui_language_screen, ui_eq_screen,
    ui_turnoff_screen,   /* newsw.c: Settings > Turn Off */
    ui_restart_screen,   /* newsw.c: Settings > Restart */
    ui_newsw_screen;     /* newsw.c: #68, pushed by ui_bootfile_changed() */

/* #286 (screens/noplay.c): SELECT on a greyed row (the library's
 * can't-play glyph) shows why instead of playing. 'why' is the row's
 * enum unplayable_reason (lib_row_unplayable()); a song, an episode or a
 * book gets the light "Can't Play Song" / "Can't Play Episode" / "Can't
 * Play Audiobook" page, a video the video
 * screen's "Can't Play Video" page (ui_video_show_why(); the song page in
 * a build without the player). Nothing plays or stops; OK or MENU returns
 * to the list as it was. False (nothing shown) when why is 0 or unknown,
 * or the push failed. */
enum ui_noplay_kind { UI_NOPLAY_SONG, UI_NOPLAY_BOOK, UI_NOPLAY_EPISODE,
                      UI_NOPLAY_VIDEO };
bool ui_noplay_show(int why, enum ui_noplay_kind kind);
/* The lists' one entry (browse.c, search.c, otglist.c): if row idx of a
 * library view can't play (lib_row_unplayable()), shows why with the kind
 * the index gave its entry (lib_row_class(): a video, a podcast episode
 * ("Can't Play Episode"), a book, else a song) and returns the reason;
 * 0 (nothing shown) if it plays. RAM only until the push. */
int ui_noplay_row(int view, int idx);

/* the first-start battery question (screens/battq.c, battcell.h) */
extern const struct ui_screen_ops ui_battq_screen;

/* -- U1 shared helpers (P11) -------------------------------------------- */

/* A screen's state (browse.c): from the screen arena (screen_stack.h),
 * released with the screen. If the arena is full, a pinned core_alloc
 * block, but only while audio is stopped (re-checked with no yield before
 * the allocation; it would shrink the audio buffer); s->handle then holds
 * it and ui_screen_free() (call it from leave()) frees it and lets the
 * audio buffer grow back. NULL if neither works. Zeroed. */
void *ui_screen_alloc(struct ui_screen *s, size_t size);
void  ui_screen_free(struct ui_screen *s);

/* A single-line label centred in a row 'h' px tall at x (row viewport,
 * the list's font), for rows whose text the list does not draw (a grey
 * "More...", the On-The-Go actions): a draw_extra hook body. */
void  ui_row_text(const char *text, int x, int h, unsigned fg);

/* playlists.c: the .m3u / .m3u8 files directly under /Playlists and the
 * synced iTunes playlists (itdbname.h, files of ours in UI_PL_ITDIR), read
 * once (two opendirs), names packed into names[] (at most 'bytes'), their
 * offsets in off[] (at most 'max'), sorted case-insensitively, or
 * the newest file first if 'when' (room for 'max') is given. Returns
 * the count. ui_pl_play() replaces the playlist with one of them (a name
 * from that list) and shows Now Playing; false if empty or unreadable. */
#define UI_PL_DIR "/Playlists"
#define UI_PL_ITDIR ROCKBOX_DIR "/itpl"
/* the name to show for a file name of that list */
void  ui_pl_label(const char *file, char *buf, size_t len);
/* "12 Songs", and how long they last if that is known */
const char *ui_songs_label(int n, uint32_t secs, char *buf, size_t len);
/* (sig: room for 'max' too, or NULL: a number that is another one once the
 * file is changed) */
int   ui_pl_read_dir(short *off, char *names, uint32_t *when,
                     uint32_t *sig, int max,
                     int bytes);
enum { UI_PL_BY_TITLE, UI_PL_BY_NEWEST, UI_PL_ORDERS };  /* ipodui_pl_order */
/* Rename or Delete the playlist at the open list's row, one of /Playlists
 * (plname.c; arg: its file name, which has to outlast the screen) */
void  ui_pl_edit_open(bool del);
extern const struct ui_screen_ops ui_plname_screen, ui_pldel_screen;
/* ui_plname_screen for something else than the file it is given: 'what' is
 * for the next push */
enum { UI_NAME_PL, UI_NAME_NEW_PL, UI_NAME_FOLDER, UI_NAME_NEW_FOLDER,
       UI_NAME_EQ };
void  ui_plname_open(int what, const char *file, int folder);
/* The hold menu's New Playlist, New Folder ... on the Playlists list
 * (enum ui_hold_item), and what became of a name */
void  ui_pl_folder_act(int item);
void  ui_pl_named(int what, const char *name, int folder);
/* Podcast episodes deleted on the player (epdelete.c): how many could be, of
 * row idx of a view: that episode, or a show's played ones; the question */
int  ui_ep_deletable(int view, int idx, bool played);
void ui_ep_delete_open(int view, int idx, bool played);
/* mixes.c: the Smart Mixes that are not hidden into m[LIB_MIX_MAX]; the two
 * are the hold menu's, for the page it was opened on */
struct lib_mix;
int  ui_mixes_shown(struct lib_mix *m);
void ui_mix_songs_open(void);
void ui_mix_hide(bool hide);            /* false: all are back */
void  ui_pl_renamed(const char *name);  /* the list goes to that row */
/* song 'pos' off the open playlist page's playlist; < 0: not done */
int   ui_pl_song_remove(int pos);
/* Album Flow over the open Playlists list, at its row */
void  ui_pl_flow_open(void);
/* Album Flow over Now Playing (on top), at the album that plays */
void  ui_np_flow_open(void);
bool  ui_pl_play(const char *name);
/* /Playlists changed (On-The-Go Save): the Playlists screen re-reads it
 * when it next draws in full. No I/O here. */
void  ui_pl_changed(void);
/* "Add to Playlist": asks which for a row's songs (view <= 0: track tc_idx of
 * the database gen) */
void  ui_pl_add_open(int view, int idx, long tc_idx, int gen);

/* control.c: the Control Center, SELECT and MENU together (ui_quick_open()),
 * and the rows of the Quick Menu it shows (settings.c, in quick_rows[]'s
 * order) */
extern const struct ui_screen_ops ui_control_screen;
enum ui_quick { UI_QUICK_BRIGHTNESS, UI_QUICK_SHUFFLE, UI_QUICK_REPEAT,
                UI_QUICK_NIGHT, UI_QUICK_THEME, UI_QUICK_EQ };
#define UI_QUICK_TILES  5       /* the tiles one can choose: a row in 4 bits
                                 * each, the first in the lowest */
#define UI_QUICK_TILES_DEFAULT \
    (UI_QUICK_SHUFFLE | UI_QUICK_REPEAT << 4 | UI_QUICK_NIGHT << 8 \
     | UI_QUICK_THEME << 12 | UI_QUICK_EQ << 16)
int  ui_quick_rows(void);       /* how many rows there are */
/* The second page has a tile for each bit of ipodui_tiles2, UI_QUICK_PAGE2 at
 * most, in the order of the rows: the Quick Menu's and, after them, more that
 * only this page can have (ui_quick_all() in all). The default: Crossfeed,
 * Backlight, Sound Check, Mono, Wake Screen, USB Mode. */
#define UI_QUICK_PAGE2  9
#define UI_QUICK_PAGE2_DEFAULT \
    (1 << 6 | 1 << 8 | 1 << 12 | 1 << 13 | 1 << 17 | 1 << 18)
int  ui_quick_all(void);
/* A menu's row held: opens the Control Center at its tile, which it gets on
 * the second page if it has none. False: not a row a tile can have. */
struct ui_menu_item;
bool ui_quick_add(const struct ui_menu_item *it);
const char *ui_quick_row(enum ui_quick row, const char **value);
void ui_quick_act(enum ui_quick row);
void ui_quick_list(void);

/* upnext.c: the songs that follow, and what the hold menu puts there.
 * ui_queue_can_add(): music plays (not a book); ui_queue_has_end(): not
 * Shuffle Songs, which goes on for ever. ui_queue_add(): the songs of row
 * 'idx' of a library view after the one that plays, or at the end; 0 if
 * any went in. */
extern const struct ui_screen_ops ui_upnext_screen;
bool ui_queue_can_add(void);
bool ui_queue_has_end(void);
int  ui_queue_add(int view, int idx, bool next);
int  ui_queue_drop(int row);            /* out of Up Next; -1: all of it */

/* otglist.c: the On-The-Go store changed under the On-The-Go list (the
 * hold menu's Add or Remove): an open list reopens its view when it
 * next draws in full. */
void  ui_otg_changed(void);

/* U2b's screens: arg (the Settings row passes its label) is ignored by
 * all of them, which set their own title; ui_about_screen keeps that
 * contract too (devmode arms on its pointer). */

/* U2b (screens/language.c): the split value list of the Settings leaf
 * screens (Language, EQ, Time Zone region and city). SELECT calls set();
 * its result says how many screens to leave: 0 stay, 1 this list, 2 this
 * list and the value list below it, UI_VLIST_ROOT the whole stack (hold
 * MENU's slide). arg: const struct ui_vlist *, which must outlive the
 * screen. The panel is the tile of 'art' (panels.h) titled 'title', with
 * caption(selected) below it. State in the screen arena. */
#define UI_VLIST_ROOT (-1)
struct ui_vlist {
    short title;                        /* LANG_* (header and panel) */
    short art;                          /* panelart glyph or UI_TILE_* */
    int  (*count)(void);
    int  (*get)(void);                  /* highlighted row on entry */
    int  (*set)(int idx);
    const char *(*label)(int idx, char *buf, size_t len);
    const char *(*caption)(int idx, char *buf, size_t len);   /* or NULL */
};
extern const struct ui_screen_ops ui_vlist_screen;
/* an open value list asks count() again when it next draws in full */
void ui_vlist_changed(void);
/* A named screen that is the value list 'listp' (a const struct ui_vlist
 * *): forwards to ui_vlist_screen (EQ, Language). */
#define UI_VLIST_SCREEN(sym, nm, listp)                                    \
    static int sym##_enter(struct ui_screen *s, const void *arg)           \
    { (void)arg; return ui_vlist_screen.enter(s, (listp)); }               \
    static void sym##_draw(struct ui_screen *s, unsigned d)                \
    { ui_vlist_screen.draw(s, d); }                                        \
    static enum ui_result sym##_input(struct ui_screen *s,                 \
                                      const struct ui_input *in)           \
    { return ui_vlist_screen.input(s, in); }                               \
    static int sym##_tick(struct ui_screen *s)                             \
    { return ui_vlist_screen.tick(s); }                                    \
    static void sym##_panel(struct ui_screen *s, const struct ui_panel *p) \
    { ui_vlist_screen.draw_into_panel(s, p); }                             \
    const struct ui_screen_ops sym = {                                     \
        .name = nm, .enter = sym##_enter, .leave = NULL,                   \
        .draw = sym##_draw, .input = sym##_input, .timeout = NULL,         \
        .tick = sym##_tick, .draw_into_panel = sym##_panel }
/* Reset Settings pushes the language list with this: SELECT then lands
 * on the main menu (COMP-7) */
extern const struct ui_vlist ui_language_after_reset;
/* U2b (screens/eq.c): applies the stored EQ preset (ipodui_eq_preset) to
 * the bands, precut and enable (Reset), and the preset's name (the
 * Settings EQ caption, U2a) */
void ui_eq_apply(void);
const char *ui_eq_name(void);
/* #352 (screens/eq.c): each UI pass, the preset table of the output
 * rate's family (a change re-applies; no file I/O); and whether the
 * presets play flat now (a high rate without a table: the captions) */
void ui_eq_rate_poll(void);
bool ui_eq_presets_paused(void);

/* #270 (screens/audiophile.c): Settings > Audiophile > High Sample Rate's
 * first turn-on (the warning, the self-test, its result) */
extern const struct ui_screen_ops ui_ap_hirate_screen;
/* #270: the main loop's poll, each lit pass at rest: a high-rate
 * fallback's popup pushed over the top screen, once per fallback. True
 * when it pushed (the pass starts again with the new top) */
bool ui_ap_popup_poll(void);

/* The players' brightness (brightness.c): a live step, its percentage, and
 * the save when the page or the video is left */
void ui_brightness_step(int clicks);
int  ui_brightness_pct(void);
void ui_brightness_save(void);

#endif /* _IPODUI_SCREENS_H_ */
