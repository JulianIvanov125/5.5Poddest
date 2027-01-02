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
 * iPod UI shell: the Settings tree (#38)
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

/* The stock 2.0.5 Settings tree as a split screen (spec settings.md,
 * catalogue 7.1, owner photos settings-01 ... settings-17): 17 rows
 * (plus Audiophile after Sound Check, #270: a deliberate difference, in
 * 0.9.0; IPODUI_AUDIOPHILE, ipodvideo.h, builds it out of 0.8.3),
 * each with its tile panel; blue inline values on Shuffle, Repeat, Sound
 * Check, Clicker and Sort By, which SELECT cycles in place; Backlight a
 * split value list (backlight-values.jpg); Audiobooks a short submenu
 * (#59): Playback Speed, the full-screen speed prompt (audiobooks-speed.jpg,
 * Phase 6), and Sort By Title | Author. Phase 11 wires every row:
 * Main Menu and Music Menu open the checklists (checklist.c), Volume Limit
 * the dark limit screen (vlimit.c), and About, Brightness, EQ, Date & Time,
 * Language, Legal and Reset Settings their own screens (U2b). Sort By is
 * the stored setting ipodui_sort_last; the EQ panel caption is the preset.
 *
 * The rows are a struct ui_menu that menu.c draws. Its labels come from
 * the language (ui_settings_init(), at shell start), so the item array
 * is writable; an inline value rides in the label after UI_VALUE_SEP
 * (paint.h), composed into a small buffer per value row (5 x 48 B). */

#include "config.h"
#include <stdio.h>
#include <string.h>
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "font.h"
#include "logf.h"
#include "settings.h"
#include "powermgmt.h"
#include "ipodui/sleepend.h"
#include "ipodui/fe_be.h"   /* P19 S1: settings saves cross */
#include "lang.h"
#include "audio.h"
#include "playlist.h"
#include "misc.h"
#include "backlight.h"
#include "timefuncs.h"
#include "ipodui/theme.h"
#include "ipodui/night.h"
#include "ipodui/afteralbum.h"
#include "ipodui/paint.h"
#include "ipodui/list.h"
#include "ipodui/rowart.h"
#include "crossfeed.h"
#include "wide.h"
#include "tape.h"
#include "sound.h"
#include "ipodui/menu.h"
#include "ipodui/preview.h"
#include "ipodui/screens/panels.h"
#include "ipodui/screens/setwidgets.h"
#include "ipodui/screens/screens.h"    /* the P11 screens */
#include "ipodui/screens/checklist.h"
#include "ipodui/vlimit.h"
#include "ipodui/panelart.h"
#include "ipodui/ab_book.h"
#include "ipodui/lib_shuffle.h"
#include "ipodui/usbscreen.h"            /* UI_USB_MODE_* */
#include "ipodui/np_playback.h"         /* np_pb_set_repeat() */
#include "ipodui/library.h"
#include "ipodui/anim.h"
#include "ipodui/screen_stack.h"
#include "audiophile.h"            /* #270: Settings > Audiophile */
#ifdef HAVE_BCMFW_VIDEO
#include "ipodui/screens/video.h"
#endif

/* -- tiles ------------------------------------------------------------------ */

/* An item's panel: its tile art and caption (preview_arg of the item). */
struct set_tile {
    int title;                                  /* LANG_* */
    int art;                                    /* panelart / UI_TILE_* */
    const char *(*caption)(char *buf, size_t len);   /* NULL: none */
};

#define ART_SHUFFLE (-1)        /* 'art': Shuffle's, by its value */
static int shuffle_art(void);

static int tile_draw(const struct ui_panel *p, const void *arg, long phase)
{
    const struct set_tile *t = arg;
    char buf[64];
    int art = t->art == ART_SHUFFLE ? shuffle_art() : t->art;

    (void)phase;
    ui_panel_draw_tile(p, str(t->title), art,
                       t->caption ? t->caption(buf, sizeof(buf)) : NULL);
    return ui_panel_tile_wake(art);     /* the calendar turns at midnight */
}

const struct ui_preview_ops ui_preview_settings_tile = {
    "tile", tile_draw, NAV_REST_ICON, UI_PANEL_XFADE };

/* -- values ------------------------------------------------------------------ */

static void changed(void)
{
    fe_settings_save();
    ui_invalidate(UI_DIRTY_BODY);   /* rows (menu.c rebuilds, refresh()) */
    ui_panel_invalidate();          /* the caption */
}

static int shuffle_value(void)
{
    return global_settings.ipodui_shuffle_lists;
}

static void act_shuffle(void)
{
    /* stock order: Off -> Songs -> Albums (owner, #38 end review), then
     * Except Albums */
    global_settings.ipodui_shuffle_lists =
        (shuffle_value() + 1) % LIB_LISTS_NUM;
    lib_shuffle_lists_changed();
    UPDATE_TRACE("settings shuffle=%d", shuffle_value());
    changed();
}

/* a list of music, playing or paused: not a book, a podcast or a video */
static bool music_plays(void)
{
    struct mp3entry *id3 = audio_status() ? audio_current_track() : NULL;

    return id3 && !id3->is_audiobook && !id3->is_podcast
           && !ab_book_playing();
}

static void act_repeat(void)
{
    /* stock order: Off -> One -> All -> Off, with the album of the playing
     * song after All */
    switch (np_pb_repeat_shelf())
    {
        case NP_REPEAT_OFF: np_pb_set_repeat(NP_REPEAT_ONE); break;
        case NP_REPEAT_ONE: np_pb_set_repeat(NP_REPEAT_ALL); break;
        case NP_REPEAT_ALL: np_pb_set_repeat(music_plays() ? NP_REPEAT_ALBUM
                                                           : NP_REPEAT_OFF);
                            break;
        default:            np_pb_set_repeat(NP_REPEAT_OFF); break;
    }
    changed();
}

/* Shuffle as it is heard: the setting, or with that Off the mode of a list
 * that was started shuffled */
static int shuffle_now_value(void)
{
    return shuffle_value() == LIB_LISTS_OFF && music_plays()
           ? (int)np_pb_shuffle() : shuffle_value();
}

/* The Quick Menu's and the Control Center's Shuffle goes on from there */
static void act_shuffle_now(void)
{
    global_settings.ipodui_shuffle_lists = shuffle_now_value();
    act_shuffle();
}

static bool sound_check_on(void)
{
    return global_settings.replaygain_settings.type != REPLAYGAIN_OFF;
}

static void act_sound_check(void)
{
    global_settings.replaygain_settings.type =
        sound_check_on() ? REPLAYGAIN_OFF : REPLAYGAIN_TRACK;
    replaygain_update();
    changed();
}

/* Clicker (owner 2026-10-20): Off or On. On is both the click mixed
 * into the audio (the soft click, ipodui/clicktone.h, heard in headphones) and
 * the piezo line, which drives the haptic mod; never one without the
 * other. A unit saved with only one half on counts as On, and stepping
 * from it goes to Off. */
#define CLICKER_LEVEL 2     /* any level > 0: the soft click's own level
                             * is set in clicktone.h */

static bool clicker_on(void)
{
#ifdef HAVE_HARDWARE_CLICK
    if (global_settings.keyclick_hardware)
        return true;
#endif
    return global_settings.keyclick > 0;
}

static void act_clicker(void)
{
    bool on = !clicker_on();

    global_settings.keyclick = on ? CLICKER_LEVEL : 0;
#ifdef HAVE_HARDWARE_CLICK
    global_settings.keyclick_hardware = on;
#endif
    changed();
}

/* Sort By: First / Last name. Stored (ipodui_sort_last, P11) and shown as
 * stock does; it orders nothing until Contacts exists. */
static void act_sort(void)
{
    global_settings.ipodui_sort_last = !global_settings.ipodui_sort_last;
    changed();
}

static const short shuffle_ids[] = { LANG_OFF, LANG_IPODUI_SONGS,
                                     LANG_IPODUI_ALBUMS,
                                     LANG_IPODUI_SHUF_EXCEPT };

static int shuffle_lang(void)
{
    return shuffle_ids[shuffle_value()];
}

static int shuffle_now_lang(void)
{
    return shuffle_ids[shuffle_now_value()];
}

/* Off: two parallel arrows; Songs or Albums: crossed (owner photo
 * settings-02-shuffle, owner note 2026-10-08) */
static int shuffle_art(void)
{
    return shuffle_value() == LIB_LISTS_OFF ? PANELART_SHUFFLE
                                       : PANELART_SHUFFLE_ON;
}

static int repeat_lang(void)
{
    return global_settings.repeat_mode == REPEAT_ONE ? LANG_IPODUI_ONE :
           np_pb_repeat_shelf() == NP_REPEAT_ALBUM ? LANG_ID3_ALBUM :
           global_settings.repeat_mode == REPEAT_ALL ? LANG_ALL : LANG_OFF;
}

static int sound_check_lang(void)
{
    return sound_check_on() ? LANG_ON : LANG_OFF;
}

static int clicker_lang(void)
{
    return clicker_on() ? LANG_ON : LANG_OFF;
}

static int clicker_cap_lang(void)
{
    return clicker_on() ? LANG_IPODUI_CAP_CLICKER_ON
                        : LANG_IPODUI_CAP_CLICKER_OFF;
}

static int sort_lang(void)
{
    return global_settings.ipodui_sort_last ? LANG_IPODUI_LAST
                                            : LANG_IPODUI_FIRST;
}

/* Audiobooks: the speed (enum ab_speed; out of range reads as Normal) */
static int speed_value(void)
{
    int v = global_settings.ipodui_ab_speed;
    /* 1.5x and 2x, set in Now Playing, show as Faster */
    return v >= 0 && v < AB_SPEED_COUNT ? MIN(v, AB_SPEED_FASTER)
                                        : AB_SPEED_DEFAULT;
}

/* the Playback Speed panel caption follows the value (⚠️14); the
 * Settings row says what the submenu sets (owner, 2026-10-10) */
static int speed_cap_lang(void)
{
    static const short ids[AB_SPEED_SEGS] = {
        LANG_IPODUI_CAP_SLOWER, LANG_IPODUI_CAP_NORMAL,
        LANG_IPODUI_CAP_FASTER };
    return ids[speed_value()];
}

/* Audiobooks > Sort By (#59): Title or Author (enum lib_book_order; out
 * of range reads as Title) */
static bool ab_by_author(void)
{
    return global_settings.ipodui_ab_sort == LIB_BOOKS_BY_AUTHOR;
}

static int ab_sort_lang(void)
{
    return ab_by_author() ? LANG_IPODUI_AB_SORT_AUTHOR
                          : LANG_IPODUI_AB_SORT_TITLE;
}

static void act_ab_sort(void)
{
    global_settings.ipodui_ab_sort = ab_by_author() ? LIB_BOOKS_BY_TITLE
                                                    : LIB_BOOKS_BY_AUTHOR;
    lib_set_book_order(global_settings.ipodui_ab_sort);
    UPDATE_TRACE("settings ab sort=%s", ab_by_author() ? "author" : "title");
    changed();
}

#ifdef IPODUI_AUDIOPHILE   /* 0.9.0 (ipodvideo.h scope switch) */
/* Audiophile (#270): High Sample Rate is an inline On/Off that SELECT
 * flips. Off -> On runs the warning and the self-test first
 * (screens/audiophile.c) unless this unit already passed a rate (the
 * stored mask decides; a unit that passed none is asked again). On ->
 * Off at once, no prompt. Stereo Width is a split value list (the
 * Backlight pattern). The back end (apps/audiophile.h) applies and saves
 * both. */
static int hirate_lang(void)
{
    return global_settings.ipodui_hirate ? LANG_ON : LANG_OFF;
}

static void act_hirate(void)
{
    int ok = global_settings.ipodui_hirate_ok;

    if (global_settings.ipodui_hirate)
        audiophile_set_hirate(false);
    else if ((ok & AP_TESTED) && (ok & (AP_RATE_88 | AP_RATE_96)))
        audiophile_set_hirate(true);
    else
    {
        ui_push(&ui_ap_hirate_screen, NULL);
        return;
    }
    UPDATE_TRACE("audiophile hirate=%d",
                 (int)global_settings.ipodui_hirate);
    changed();
}

/* Hi-Res 128x (0.9.0, owner 2026-11-13): an inline On/Off after Stereo
 * Width, the High Sample Rate pattern: the first turn-on runs its own
 * warning and self-test (the prompt in 128x mode). It acts only while
 * Hi-Res plays 88.2/96 kHz; with Hi-Res off it still toggles (the choice
 * waits) and its caption says it needs Hi-Res (the shell has no greyed
 * rows, and a hidden row could not say why) */
static int osr128_lang(void)
{
    return global_settings.ipodui_osr128 ? LANG_ON : LANG_OFF;
}

static void act_osr128(void)
{
    int ok = global_settings.ipodui_osr128_ok;

    if (global_settings.ipodui_osr128)
        audiophile_set_osr128(false);
    else if ((ok & AP_TESTED) && (ok & (AP_RATE_88 | AP_RATE_96)))
        audiophile_set_osr128(true);
    else
    {
        ui_push(&ui_ap_hirate_screen, (const void *)1);
        return;
    }
    UPDATE_TRACE("audiophile 128x=%d", (int)global_settings.ipodui_osr128);
    changed();
}

static int width_value(void)
{
    int v = global_settings.ipodui_width3d;
    return (v >= 0 && v < AP_WIDTH_STEPS) ? v : AP_WIDTH_OFF;
}

static const short width_lang[AP_WIDTH_STEPS] = {
    LANG_OFF, LANG_IPODUI_AP_WIDTH_LOW, LANG_IPODUI_AP_WIDTH_MEDIUM,
    LANG_IPODUI_AP_WIDTH_HIGH };

static const char *width_label(int i, char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(width_lang[i]);
}

static void width_set(int i)
{
    audiophile_set_width(i);
    UPDATE_TRACE("audiophile width=%d", i);
}
#endif

/* Appearance: Theme and Cover Colors step in their rows, Accent Color is
 * a value list. The whole screen is painted again in the new colours. */
static void recolour(void)
{
    ui_theme_colours();
    ui_rowart_recolour();
    ui_invalidate(UI_DIRTY_ALL);
    UPDATE_TRACE("appearance dark=%d tone=%d accent=%d cover=%d",
                 (int)ui_dark, ui_tone, global_settings.ipodui_accent,
                 (int)global_settings.ipodui_cover_colours);
}

/* Theme's values, in the order its row goes through them */
static const struct { short lang; bool dark; unsigned char tone; } looks[] = {
    { LANG_IPODUI_LIGHT, false, UI_TONE_PLAIN },
    { LANG_IPODUI_SEPIA, false, UI_TONE_WARM },
    { LANG_IPODUI_DARK,  true,  UI_TONE_PLAIN },
    { LANG_IPODUI_AMBER, true,  UI_TONE_WARM },
    { LANG_IPODUI_BLACK, true,  UI_TONE_BLACK },
};

static int look_now(void)
{
    int i;

    for (i = ARRAYLEN(looks) - 1; i > 0; i--)
        if (looks[i].dark == global_settings.ipodui_dark
            && looks[i].tone == global_settings.ipodui_tone)
            return i;
    return global_settings.ipodui_dark ? 2 : 0;
}

static int theme_lang(void)
{
    return looks[look_now()].lang;
}

static void act_theme(void)
{
    int i = (look_now() + 1) % ARRAYLEN(looks);

    global_settings.ipodui_dark = looks[i].dark;
    global_settings.ipodui_tone = looks[i].tone;
    recolour();
    changed();
}

/* Night Mode: off, on, by the clock (night.c) */
static int night_lang(void)
{
    static const short lang[UI_NIGHT_N] = { LANG_OFF, LANG_ON,
                                            LANG_IPODUI_AUTOMATIC };
    return lang[global_settings.ipodui_night % UI_NIGHT_N];
}

static void act_night(void)
{
    global_settings.ipodui_night =
        (global_settings.ipodui_night + 1) % UI_NIGHT_N;
    ui_night_poll(true);
    changed();
}

static void act_warm(void)
{
    global_settings.ipodui_night_warm = !global_settings.ipodui_night_warm;
    if (ui_night)
        recolour();
    changed();
}

static void act_format(void)
{
    global_settings.ipodui_format = !global_settings.ipodui_format;
    changed();
}

static const char *hour_label(int i, char *buf, size_t len)
{
    snprintf(buf, len, "%d:00", i);
    return buf;
}

static int night_from(void) { return global_settings.ipodui_night_from; }
static int night_until(void) { return global_settings.ipodui_night_until; }

static void set_night_from(int i)
{
    global_settings.ipodui_night_from = i;
    ui_night_poll(true);
}

static void set_night_until(int i)
{
    global_settings.ipodui_night_until = i;
    ui_night_poll(true);
}

/* The most volume at night: Off, or a part of the volume bar */
static int night_vol(void) { return global_settings.ipodui_night_vol / 10; }

static const char *night_vol_label(int i, char *buf, size_t len)
{
    if (i == 0)
        return str(LANG_OFF);
    snprintf(buf, len, "%d%%", i * 10);
    return buf;
}

static void set_night_vol(int i)
{
    global_settings.ipodui_night_vol = i * 10;
    ui_night_volume();
}

/* The Warm Tint by night and by day; night_vol_label() names them */
static int night_tint(void) { return global_settings.ipodui_night_tint / 10; }
static int day_tint(void) { return global_settings.ipodui_tint / 10; }

static void set_night_tint(int i)
{
    global_settings.ipodui_night_tint = i * 10;
    ui_night_tint();
}

static void set_day_tint(int i)
{
    global_settings.ipodui_tint = i * 10;
    ui_night_tint();
}

static void act_half(void)
{
    global_settings.ipodui_half_stars = !global_settings.ipodui_half_stars;
    changed();
}

static void act_batt_pct(void)
{
    global_settings.ipodui_batt_pct = !global_settings.ipodui_batt_pct;
    ui_invalidate(UI_DIRTY_HEADER);
    changed();
}

static const unsigned char slide_secs[] = { 2, 4, 6, 10, 20, 30 };

static int slide_value(void)
{
    int i;

    for (i = 0; i < (int)ARRAYLEN(slide_secs) - 1
                && slide_secs[i] < global_settings.ipodui_slide_secs; i++)
        ;
    return i;
}

static void slide_set(int i)
{
    global_settings.ipodui_slide_secs = slide_secs[i];
}

static const char *slide_label(int i, char *buf, size_t len)
{
    snprintf(buf, len, str(LANG_IPODUI_SECONDS), slide_secs[i]);
    return buf;
}

static void act_slide_random(void)
{
    global_settings.ipodui_slide_random =
        !global_settings.ipodui_slide_random;
    changed();
}

static void act_artists(void)
{
    global_settings.ipodui_artist_covers =
        !global_settings.ipodui_artist_covers;
    changed();
}

static const short wheel_lang[UI_WHEEL_LEVELS] = {
    LANG_IPODUI_AP_WIDTH_LOW, LANG_IPODUI_AP_WIDTH_MEDIUM,
    LANG_IPODUI_AP_WIDTH_HIGH };

static int wheel_value(void)
{
    return global_settings.ipodui_wheel;
}

static void wheel_set(int i)
{
    global_settings.ipodui_wheel = i;
}

static const char *wheel_label(int i, char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(wheel_lang[i]);
}

static const short wake_lang[UI_WAKE_KINDS] = {
    LANG_IPODUI_WAKE_ANY, LANG_IPODUI_WAKE_SELECT };

static int wake_value(void)
{
    return global_settings.ipodui_wake;
}

static void wake_set(int i)
{
    global_settings.ipodui_wake = i;
}

static const char *wake_label(int i, char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(wake_lang[i]);
}

static void act_notes(void)
{
    global_settings.ipodui_notes = !global_settings.ipodui_notes;
    changed();
}

/* UI_USB_MODE_*, in its order */
static const short usb_lang[UI_USB_MODES] = {
    LANG_IPODUI_USB_MODE_ASK, LANG_IPODUI_USB_AS_SYNC,
    LANG_IPODUI_USB_AS_DISK, LANG_IPODUI_USB_AS_DAC,
    LANG_IPODUI_USB_MODE_CHARGE };

static const short after_lang[UI_AFTER_N] = {
    LANG_IPODUI_AFTER_STOP, LANG_IPODUI_AFTER_RANDOM,
    LANG_IPODUI_AFTER_LAST };

static int after_value(void) { return global_settings.ipodui_after_album; }

static void after_set(int i)
{
    global_settings.ipodui_after_album = i;
}

/* Sleep Timer, as in Extras > Alarms (alarms.c, a module) */
static const unsigned char sl_min[] = { 0, 15, 30, 60, 90, 120 };
#define SL_N ((int)ARRAYLEN(sl_min) + 1)        /* the end of a song */

static int sl_value(void)
{
    int left = (get_sleep_timer() + 59) / 60, i;

    if (ui_sleepend_armed())
        return SL_N - 1;
    if (!get_sleep_timer_active())
        return 0;
    for (i = 1; i < SL_N - 2 && sl_min[i] < left; i++)
        ;
    return i;
}

static void sl_set(int i)
{
    if (i == SL_N - 1)
        ui_sleepend_arm();              /* nothing plays: stays off */
    else
    {
        ui_sleepend_cancel();
        set_sleeptimer_duration(sl_min[i]);
    }
    UPDATE_TRACE("settings sleep=%d", i);
}

static const char *sl_label(int i, char *buf, size_t len)
{
    if (i == 0)
        return str(LANG_OFF);
    if (i == SL_N - 1)
        return str(ui_sleepend_lang());
    snprintf(buf, len, str(LANG_IPODUI_MINUTES), sl_min[i]);
    return buf;
}

static const char *after_label(int i, char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(after_lang[i]);
}

/* The light while Hold is on: none, or as at any other time */
static bool hold_light(void)
{
    return global_settings.backlight_on_button_hold != 1;
}

static void act_hold_light(void)
{
    global_settings.backlight_on_button_hold = hold_light();
    backlight_set_on_button_hold(global_settings.backlight_on_button_hold);
    changed();
}

static bool charge_light(void)
{
    return global_settings.backlight_timeout_plugged == 0;
}

static void act_charge_light(void)
{
    global_settings.backlight_timeout_plugged
        = charge_light() ? MAX(global_settings.backlight_timeout, 5) : 0;
    backlight_set_timeout_plugged(global_settings.backlight_timeout_plugged);
    changed();
}

static int usb_value(void) { return global_settings.ipodui_usb_mode; }

static void usb_set(int i)
{
    global_settings.ipodui_usb_mode = i;
    UPDATE_TRACE("settings usb=%d", i);
}

static const char *usb_label(int i, char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(usb_lang[i]);
}

static int cover_lang(void)
{
    return global_settings.ipodui_cover_colours ? LANG_ON : LANG_OFF;
}

static void act_cover(void)
{
    global_settings.ipodui_cover_colours =
        !global_settings.ipodui_cover_colours;
    recolour();
    changed();
}

static const short accent_lang[UI_ACCENT_N] = {
    LANG_IPODUI_BLUE, LANG_IPODUI_GRAPHITE, LANG_IPODUI_RED,
    LANG_IPODUI_ORANGE, LANG_IPODUI_GREEN, LANG_IPODUI_PURPLE,
    LANG_IPODUI_PINK, LANG_IPODUI_YELLOW, LANG_IPODUI_LIME, LANG_IPODUI_TEAL,
    LANG_IPODUI_INDIGO, LANG_IPODUI_BROWN, LANG_IPODUI_SKY };

static int accent_value(void)
{
    int v = global_settings.ipodui_accent;
    return v >= 0 && v < UI_ACCENT_N ? v : UI_ACCENT_BLUE;
}

static const char *accent_label(int i, char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(accent_lang[i]);
}

static void accent_set(int i)
{
    global_settings.ipodui_accent = i;
    recolour();
}

/* Effects: Crossfeed (Off, or one of three levels: how loud the other
 * channel is in each ear), Mono Audio and Song Speed. Crossfeed's levels
 * keep direct + cross at or under 1, so nothing clips. */
static const struct {
    unsigned char type;
    signed char direct;                 /* dB x 10 */
    signed char cross;
} cf_levels[] = {
    { CROSSFEED_TYPE_NONE, -15, -60 },  /* Rockbox's defaults */
    { CROSSFEED_TYPE_MEIER, -15, -60 },
    { CROSSFEED_TYPE_CUSTOM, -26, -116 },
    { CROSSFEED_TYPE_CUSTOM, -36, -95 },
};

static const short cf_lang[ARRAYLEN(cf_levels)] = {
    LANG_OFF, LANG_IPODUI_AP_WIDTH_LOW, LANG_IPODUI_AP_WIDTH_MEDIUM,
    LANG_IPODUI_AP_WIDTH_HIGH };

static int cf_value(void)
{
    int t = global_settings.crossfeed;

    return t == CROSSFEED_TYPE_NONE ? 0 : t == CROSSFEED_TYPE_MEIER ? 1 :
           (int)global_settings.crossfeed_cross_gain
               > (cf_levels[2].cross + cf_levels[3].cross) / 2 ? 3 : 2;
}

static const char *cf_label(int i, char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(cf_lang[i]);
}

static void cf_set(int i)
{
    global_settings.crossfeed = cf_levels[i].type;
    global_settings.crossfeed_direct_gain = cf_levels[i].direct;
    global_settings.crossfeed_cross_gain = cf_levels[i].cross;
    global_settings.crossfeed_hf_attenuation = -160;
    global_settings.crossfeed_hf_cutoff = 700;
    dsp_set_crossfeed_type(global_settings.crossfeed);
    dsp_set_crossfeed_direct_gain(global_settings.crossfeed_direct_gain);
    dsp_set_crossfeed_cross_params(global_settings.crossfeed_cross_gain,
                                   global_settings.crossfeed_hf_attenuation,
                                   global_settings.crossfeed_hf_cutoff);
    UPDATE_TRACE("effects crossfeed=%d", i);
}

static int wide_value(void) { return global_settings.ipodui_wide; }

static void wide_set(int i)
{
    global_settings.ipodui_wide = i;
    dsp_wide_enable(i);
    UPDATE_TRACE("effects surround=%d", i);
}

static int tape_value(void) { return global_settings.ipodui_tape; }

static const char *tape_label(int i, char *buf, size_t len)
{
    static const short lang[TAPE_NUM_KINDS] = {
        LANG_OFF, LANG_IPODUI_TAPE_CASSETTE, LANG_IPODUI_TAPE_REEL,
        LANG_IPODUI_TAPE_WORN, LANG_IPODUI_TAPE_VINYL };

    (void)buf; (void)len;
    return str(lang[i]);
}

static void tape_set(int i)
{
    global_settings.ipodui_tape = i;
    dsp_tape_enable(i);
    UPDATE_TRACE("effects analog=%d", i);
}

/* Effects > Sound Check: by song, or by album (its own steps kept) */
static const struct {
    unsigned char type;
    short lang;
} sc_types[] = {
    { REPLAYGAIN_OFF, LANG_OFF }, { REPLAYGAIN_TRACK, LANG_IPODUI_SONGS },
    { REPLAYGAIN_ALBUM, LANG_IPODUI_ALBUMS },
};

static int sc_value(void)
{
    int i = ARRAYLEN(sc_types) - 1;

    while (i > 0 && sc_types[i].type
                    != global_settings.replaygain_settings.type)
        i--;
    return i;
}

static const char *sc_label(int i, char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(sc_types[i].lang);
}

static void sc_set(int i)
{
    global_settings.replaygain_settings.type = sc_types[i].type;
    replaygain_update();
    UPDATE_TRACE("effects sound check=%d", i);
}

static bool mono_on(void)
{
    return global_settings.channel_config == SOUND_CHAN_MONO;
}

static void act_mono(void)
{
    global_settings.channel_config = mono_on() ? SOUND_CHAN_STEREO
                                               : SOUND_CHAN_MONO;
    sound_set_channels(global_settings.channel_config);
    UPDATE_TRACE("effects mono=%d", (int)mono_on());
    changed();
}

#ifdef HAVE_PITCHCONTROL
static const unsigned char sp_values[] = {
    50, 60, 70, 75, 80, 85, 90, 95, 100, 105, 110, 115, 120, 125, 135, 150,
    175, 200 };
#define SP_COUNT ((int)ARRAYLEN(sp_values))

static int sp_index(void)
{
    int i;

    for (i = 0; i < SP_COUNT - 1; i++)
        if (sp_values[i] >= global_settings.ipodui_song_speed)
            break;
    return i;
}

static const char *sp_label(int i, char *buf, size_t len)
{
    snprintf(buf, len, str(LANG_IPODUI_PERCENT), sp_values[i]);
    return buf;
}

static void sp_set(int i)
{
    global_settings.ipodui_song_speed = sp_values[i];
    ab_speed_changed();                 /* at once to a playing song */
}

#endif

/* Backlight (stock values; no 15 s): seconds, -1 = Off, 0 = Always On */
static const signed char bl_values[] = { -1, 2, 5, 10, 20, 30, 0 };
#define BL_COUNT ((int)ARRAYLEN(bl_values))

static int bl_index(void)
{
    int i, best = 3;                            /* 10 Seconds, the default */
    int v = global_settings.backlight_timeout;

    for (i = 0; i < BL_COUNT; i++)
        if (bl_values[i] == v)
            return i;
    /* A stored value outside the list (an old 15 s): the nearest timed
     * entry, so the caption names what the screen really does. */
    if (v > 0) {
        int d, bd = 1000;
        for (i = 1; i < BL_COUNT - 1; i++) {
            d = bl_values[i] > v ? bl_values[i] - v : v - bl_values[i];
            if (d < bd) { bd = d; best = i; }
        }
    }
    return best;
}

static const char *bl_label(int i, char *buf, size_t len)
{
    if (bl_values[i] < 0)
        return str(LANG_OFF);
    if (bl_values[i] == 0)
        return str(LANG_ALWAYS_ON);
    snprintf(buf, len, str(LANG_IPODUI_SECONDS), bl_values[i]);
    return buf;
}

/* -- captions (catalogue 7.1; unphotographed values owner round) ------------------ */

#define CAPTION(name, expr) \
    static const char *cap_##name(char *buf, size_t len) \
    { (void)buf; (void)len; return (expr); }

CAPTION(shuffle, str(shuffle_value() == LIB_LISTS_EXCEPT ?
                     LANG_IPODUI_CAP_SHUF_EXCEPT :
                     shuffle_value() == LIB_LISTS_ALBUMS ?
                     LANG_IPODUI_CAP_SHUFFLE_ALBUMS :
                     shuffle_value() == LIB_LISTS_SONGS ?
                     LANG_IPODUI_CAP_SHUFFLE_SONGS :
                     LANG_IPODUI_CAP_SHUFFLE_OFF))
CAPTION(repeat, str(global_settings.repeat_mode == REPEAT_ONE ?
                    LANG_IPODUI_CAP_REPEAT_ONE :
                    global_settings.repeat_mode == REPEAT_ALL ?
                    LANG_IPODUI_CAP_REPEAT_ALL : LANG_IPODUI_CAP_REPEAT_OFF))
CAPTION(main_menu, str(LANG_IPODUI_CAP_MAIN_MENU))
CAPTION(music_menu, str(LANG_IPODUI_CAP_MUSIC_MENU))
CAPTION(volume, str(LANG_IPODUI_CAP_VOLUME_LIMIT))
CAPTION(audiobooks, str(LANG_IPODUI_CAP_AB_MENU))   /* what it sets (owner) */
CAPTION(ab_speed, str(speed_cap_lang()))
/* #352: a preset paused at 88.2/96 kHz says so instead of its name */
CAPTION(eq, (global_settings.ipodui_eq_preset >= 1 &&
                global_settings.ipodui_eq_preset <= 22 &&
                ui_eq_presets_paused())
               ? (const char *)str(LANG_IPODUI_EQ_HIRATE_PAUSE)
               : ui_eq_name())
CAPTION(sound_check, str(sound_check_on() ? LANG_IPODUI_CAP_SOUND_CHECK_ON :
                         LANG_IPODUI_CAP_SOUND_CHECK_OFF))
CAPTION(clicker, str(clicker_cap_lang()))
CAPTION(sort, str(global_settings.ipodui_sort_last ?
                  LANG_IPODUI_CAP_SORT_LAST : LANG_IPODUI_CAP_SORT_FIRST))
CAPTION(ab_sort, str(ab_by_author() ? LANG_IPODUI_CAP_AB_SORT_AUTHOR :
                     LANG_IPODUI_CAP_AB_SORT_TITLE))
#ifdef IPODUI_AUDIOPHILE   /* 0.9.0 (ipodvideo.h scope switch) */
CAPTION(audiophile, str(LANG_IPODUI_CAP_AUDIOPHILE))
/* what plays now: On after a fallback this session plays at 44.1/48 */
CAPTION(ap_hirate, str(audiophile_hirate_allowed() ?
                       LANG_IPODUI_AP_CAP_HIRATE_ON :
                       LANG_IPODUI_AP_CAP_HIRATE_OFF))
CAPTION(ap_width, str(width_lang[width_value()]))
CAPTION(ap_osr128, str(!global_settings.ipodui_hirate ?
                       LANG_IPODUI_AP_CAP_OSR128_NEEDS :
                       global_settings.ipodui_osr128 ?
                       LANG_IPODUI_AP_CAP_OSR128_ON :
                       LANG_IPODUI_AP_CAP_OSR128_OFF))
#endif
CAPTION(look, str(LANG_IPODUI_CAP_APPEARANCE))
CAPTION(theme, str(theme_lang()))
CAPTION(accent, str(accent_lang[accent_value()]))
CAPTION(cover, str(LANG_IPODUI_CAP_COVER_COLOURS))
CAPTION(effects, str(LANG_IPODUI_CAP_EFFECTS))
CAPTION(wide, str(cf_lang[wide_value()]))
CAPTION(tape, tape_label(tape_value(), NULL, 0))
CAPTION(cf, str(LANG_IPODUI_CAP_CROSSFEED))
CAPTION(mono, str(LANG_IPODUI_CAP_MONO))
CAPTION(sc, sc_label(sc_value(), buf, len))
#ifdef HAVE_PITCHCONTROL
CAPTION(speed, sp_label(sp_index(), buf, len))
#endif
CAPTION(legal, str(LANG_IPODUI_CAP_LEGAL))
CAPTION(tips, str(LANG_IPODUI_CAP_TIPS))
CAPTION(restart, str(LANG_IPODUI_CAP_RESTART))
CAPTION(reset, str(LANG_IPODUI_CAP_RESET))
CAPTION(artists, str(LANG_IPODUI_CAP_ARTIST_COVERS))
CAPTION(slide, str(LANG_IPODUI_CAP_SLIDE))
CAPTION(turnoff, str(LANG_IPODUI_CAP_TURN_OFF))
CAPTION(sleep, str(LANG_IPODUI_CAP_SLEEP))

static const char *cap_backlight(char *buf, size_t len)
{
    return bl_label(bl_index(), buf, len);
}

static const char *cap_brightness(char *buf, size_t len)
{
#ifdef HAVE_BACKLIGHT_BRIGHTNESS
    int range = MAX_BRIGHTNESS_SETTING - MIN_BRIGHTNESS_SETTING;
    snprintf(buf, len, str(LANG_IPODUI_PERCENT),
             (global_settings.brightness - MIN_BRIGHTNESS_SETTING) * 100 /
             (range ? range : 1));
    return buf;
#else
    (void)buf; (void)len;
    return NULL;                                /* no brightness control */
#endif
}

static const char *cap_date(char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(LANG_IPODUI_SUNDAY + get_time()->tm_wday);
}

static const char *cap_format(char *buf, size_t len)
{
    (void)buf; (void)len;
    return "";
}

static const char *cap_notes(char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(LANG_IPODUI_CAP_NOTES);
}

static const char *cap_after(char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(LANG_IPODUI_CAP_AFTER_ALBUM);
}

static const char *cap_usb(char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(LANG_IPODUI_CAP_USB_MODE);
}

static const char *cap_wake(char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(LANG_IPODUI_CAP_WAKE);
}

static const char *cap_night(char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(LANG_IPODUI_CAP_NIGHT);
}

static const char *cap_tint(char *buf, size_t len)
{
    (void)buf; (void)len;
    return str(LANG_IPODUI_CAP_TINT);
}

static const struct set_tile
    t_format   = { LANG_IPODUI_FORMAT, PANELART_SPEAKER, cap_format },
    t_tint     = { LANG_IPODUI_TINT, PANELART_SUN, cap_tint },
    t_night    = { LANG_IPODUI_NIGHT, PANELART_SUN, cap_night },
    t_shuffle  = { LANG_SHUFFLE, ART_SHUFFLE, cap_shuffle },
    t_repeat   = { LANG_REPEAT, PANELART_REPEAT, cap_repeat },
    t_main     = { LANG_IPODUI_MAIN_MENU, PANELART_MENU, cap_main_menu },
    t_music    = { LANG_IPODUI_MUSIC_MENU, PANELART_MENU, cap_music_menu },
    t_volume   = { LANG_IPODUI_VOLUME_LIMIT, PANELART_VOLUME, cap_volume },
    t_backl    = { LANG_BACKLIGHT, PANELART_TIMER, cap_backlight },
    t_bright   = { LANG_IPODUI_BRIGHTNESS, PANELART_SUN, cap_brightness },
    t_books    = { LANG_IPODUI_AUDIOBOOKS, PANELART_BOOK, cap_audiobooks },
    t_ab_speed = { LANG_IPODUI_AB_PLAYBACK_SPEED, PANELART_BOOK,
                   cap_ab_speed },
    t_ab_sort  = { LANG_IPODUI_SORT_BY, PANELART_BOOK, cap_ab_sort },
    t_eq       = { LANG_IPODUI_EQ, PANELART_EQ, cap_eq },
    t_sound    = { LANG_IPODUI_SOUND_CHECK, PANELART_SPEAKER, cap_sound_check },
#ifdef IPODUI_AUDIOPHILE   /* 0.9.0 (ipodvideo.h scope switch) */
    t_audioph  = { LANG_IPODUI_AUDIOPHILE, PANELART_SPEAKER, cap_audiophile },
    t_ap_hirate = { LANG_IPODUI_AP_HIRATE, PANELART_SPEAKER, cap_ap_hirate },
    t_ap_width = { LANG_IPODUI_AP_WIDTH, PANELART_SPEAKER, cap_ap_width },
    t_ap_osr128 = { LANG_IPODUI_AP_OSR128, PANELART_SPEAKER, cap_ap_osr128 },
#endif
    t_clicker  = { LANG_IPODUI_CLICKER, PANELART_CLICKER, cap_clicker },
    t_date     = { LANG_IPODUI_DATE_TIME, UI_TILE_CALENDAR, cap_date },
    t_sort     = { LANG_IPODUI_SORT_BY, PANELART_CONTACTS, cap_sort },
    t_look     = { LANG_IPODUI_APPEARANCE, PANELART_SUN, cap_look },
    t_theme    = { LANG_IPODUI_THEME, PANELART_SUN, cap_theme },
    t_accent   = { LANG_IPODUI_ACCENT, PANELART_SUN, cap_accent },
    t_cover    = { LANG_IPODUI_COVER_COLOURS, PANELART_SUN, cap_cover },
    t_effects  = { LANG_IPODUI_EFFECTS, PANELART_EQ, cap_effects },
    t_wide     = { LANG_IPODUI_WIDE, PANELART_SPEAKER, cap_wide },
    t_tape     = { LANG_IPODUI_TAPE, PANELART_SPEAKER, cap_tape },
    t_half     = { LANG_IPODUI_HALF_STARS, PANELART_SUN, cap_format },
    t_batt     = { LANG_IPODUI_BATT_PCT, PANELART_SUN, cap_format },
    t_wheel    = { LANG_IPODUI_WHEEL, PANELART_CLICKER, cap_format },
    t_wake     = { LANG_IPODUI_WAKE, PANELART_SUN, cap_wake },
    t_notes    = { LANG_IPODUI_NOTES, PANELART_BOOK, cap_notes },
    t_after    = { LANG_IPODUI_AFTER_ALBUM, PANELART_MENU, cap_after },
    t_light    = { LANG_IPODUI_HOLD_LIGHT, PANELART_SUN, cap_format },
    t_artists  = { LANG_IPODUI_ARTIST_COVERS, PANELART_CONTACTS, cap_artists },
    t_slide    = { LANG_IPODUI_SLIDE_TIME, PANELART_SUN, cap_slide },
    t_sleep    = { LANG_IPODUI_X_SLEEP_TIMER, PANELART_TIMER, cap_sleep },
    t_turnoff  = { LANG_IPODUI_TURN_OFF, PANELART_RESET, cap_turnoff },
    t_usb      = { LANG_IPODUI_USB_MODE, PANELART_MENU, cap_usb },
    t_cf       = { LANG_IPODUI_CROSSFEED, PANELART_SPEAKER, cap_cf },
    t_sc       = { LANG_IPODUI_SOUND_CHECK, PANELART_SPEAKER, cap_sc },
    t_mono     = { LANG_IPODUI_MONO, PANELART_SPEAKER, cap_mono },
#ifdef HAVE_PITCHCONTROL
    t_speed    = { LANG_IPODUI_SONG_SPEED, PANELART_TIMER, cap_speed },
#endif
    t_language = { LANG_LANGUAGE, UI_TILE_WORDS, NULL },
    t_tips     = { LANG_IPODUI_TIPS, PANELART_CLICKER, cap_tips },
    t_legal    = { LANG_IPODUI_LEGAL, UI_TILE_LOGO, cap_legal },
    t_restart  = { LANG_IPODUI_NEWSW_RESTART, PANELART_RESET, cap_restart },
    t_reset    = { LANG_IPODUI_RESET_SETTINGS, PANELART_RESET, cap_reset };

/* -- Backlight: a split value list ------------------------------------------ */

/* Generic split value list (Backlight today): the current value is the
 * highlighted row on entry, no checkmark; SELECT sets it and returns. */
struct set_choice {
    int title;
    const struct set_tile *tile;
    int count;
    int  (*get)(void);
    void (*set)(int idx);
    const char *(*label)(int idx, char *buf, size_t len);
};

static void bl_set(int i)
{
    global_settings.backlight_timeout = bl_values[i];
    backlight_set_timeout(global_settings.backlight_timeout);
}

static const struct set_choice c_backlight = {
    LANG_BACKLIGHT, &t_backl, BL_COUNT, bl_index, bl_set, bl_label };

static const struct set_choice c_wheel = {
    LANG_IPODUI_WHEEL, &t_wheel, UI_WHEEL_LEVELS, wheel_value, wheel_set,
    wheel_label };
static const struct set_choice c_wake = {
    LANG_IPODUI_WAKE, &t_wake, UI_WAKE_KINDS, wake_value, wake_set,
    wake_label };
static const struct set_choice c_after = {
    LANG_IPODUI_AFTER_ALBUM, &t_after, UI_AFTER_N, after_value, after_set,
    after_label };
static const struct set_choice c_slide = {
    LANG_IPODUI_SLIDE_TIME, &t_slide, ARRAYLEN(slide_secs), slide_value,
    slide_set, slide_label };
static const struct set_choice c_sleep = {
    LANG_IPODUI_X_SLEEP_TIMER, &t_sleep, SL_N, sl_value, sl_set, sl_label };
static const struct set_choice c_usb = {
    LANG_IPODUI_USB_MODE, &t_usb, UI_USB_MODES, usb_value, usb_set,
    usb_label };
static const struct set_choice c_cf = {
    LANG_IPODUI_CROSSFEED, &t_cf, ARRAYLEN(cf_levels), cf_value, cf_set, cf_label };
static const struct set_choice c_wide = {
    LANG_IPODUI_WIDE, &t_wide, WIDE_NUM_LEVELS, wide_value, wide_set,
    cf_label };
static const struct set_choice c_tape = {
    LANG_IPODUI_TAPE, &t_tape, TAPE_NUM_KINDS, tape_value, tape_set,
    tape_label };
static const struct set_choice c_night_vol = {
    LANG_IPODUI_NIGHT_VOL, &t_night, 11, night_vol, set_night_vol,
    night_vol_label };
static const struct set_choice c_night_tint = {
    LANG_IPODUI_TINT, &t_tint, 11, night_tint, set_night_tint,
    night_vol_label };
static const struct set_choice c_tint = {
    LANG_IPODUI_TINT, &t_tint, 11, day_tint, set_day_tint, night_vol_label };
static const struct set_choice c_sc = {
    LANG_IPODUI_SOUND_CHECK, &t_sc, ARRAYLEN(sc_types), sc_value, sc_set,
    sc_label };
#ifdef HAVE_PITCHCONTROL
static const struct set_choice c_speed = {
    LANG_IPODUI_SONG_SPEED, &t_speed, SP_COUNT, sp_index, sp_set, sp_label };
#endif

static const struct set_choice c_accent = {
    LANG_IPODUI_ACCENT, &t_accent, UI_ACCENT_N, accent_value, accent_set,
    accent_label };

static const struct set_choice c_night_from = {
    LANG_IPODUI_NIGHT_FROM, &t_night, 24, night_from, set_night_from,
    hour_label };
static const struct set_choice c_night_until = {
    LANG_IPODUI_NIGHT_UNTIL, &t_night, 24, night_until, set_night_until,
    hour_label };

#ifdef IPODUI_AUDIOPHILE   /* 0.9.0 (ipodvideo.h scope switch) */
static const struct set_choice c_width = {
    LANG_IPODUI_AP_WIDTH, &t_ap_width, AP_WIDTH_STEPS, width_value,
    width_set, width_label };
#endif

struct choice_state {
    struct ui_list list;
    const struct set_choice *c;
};
/* P11 screen arena bound (screen_stack.h): the state lives in the arena */
_Static_assert(sizeof(struct choice_state) <= UI_ARENA_B_CHOICE, "choice_state: arena bound");

/* NULL once the screen has left (choice_leave() cleared it): every caller
 * checks, so a stale call does nothing. The arena block never moves. */
static struct choice_state *choice_state(struct ui_screen *s)
{
    struct choice_state *cs = s ? s->priv : NULL;

    if (cs)
        cs->list.data = cs;
    return cs;
}

static const char *choice_label(int idx, void *data, char *buf, size_t len)
{
    const struct choice_state *cs = data;
    return cs->c->label(idx, buf, len);
}

static int choice_enter(struct ui_screen *s, const void *arg)
{
    const struct set_choice *c = arg;
    const struct ui_theme *t = ui_theme;
    struct choice_state *cs = ui_arena_alloc(sizeof(*cs));
    struct viewport vp;

    if (!cs)
    {
        logf("ipodui: settings choice: arena full");
        return -1;
    }
    s->priv = cs;
    s->title = str(c->title);
    s->header_w = t->split_x;
    cs->c = c;
    memset(&vp, 0, sizeof(vp));
    vp.y = t->header_h;
    vp.width = t->split_x;
    vp.height = LCD_HEIGHT - t->header_h;
    ui_list_init(&cs->list, &vp, c->count, choice_label, cs);
    cs->list.selected = c->get();
    ui_list_set_count(&cs->list, c->count);     /* keeps it visible */
    ui_panel_select_screen(s);
    return 0;
}

/* the arena takes the state back with the screen (screen_stack.c) */
static void choice_leave(struct ui_screen *s)
{
    s->priv = NULL;
}

static void choice_draw(struct ui_screen *s, unsigned dirty)
{
    struct choice_state *cs = choice_state(s);
    int y[UI_BANDS_MAX], h[UI_BANDS_MAX], i, n;

    if (!cs)
        return;
    if (dirty & UI_DIRTY_BODY)
    {
        ui_list_draw(&cs->list, cs->list.vp.y, cs->list.vp.height);
        ui_panel_draw_now();
    }
    else if (dirty & UI_DIRTY_BAND)
    {
        n = ui_dirty_bands(y, h);
        for (i = 0; i < n; i++)
            ui_list_draw(&cs->list, y[i], h[i]);
    }
}

static enum ui_result choice_input(struct ui_screen *s,
                                   const struct ui_input *in)
{
    struct choice_state *cs = choice_state(s);
    int y[2], h[2], i, n;

    if (!cs)
        return UI_IGNORED;
    switch (in->key)
    {
        case UI_KEY_WHEEL:
            n = ui_list_move(&cs->list, in->wheel_steps, y, h);
            for (i = 0; i < n; i++)
                ui_invalidate_band(y[i], h[i]);
            return UI_HANDLED;
        case UI_KEY_SELECT:
            if (!in->release || in->long_press)
                return UI_HANDLED;
            cs->c->set(cs->list.selected);
            fe_settings_save();
            return UI_POP;
        default:
            return UI_IGNORED;
    }
}

static int choice_tick(struct ui_screen *s)
{
    struct choice_state *cs = choice_state(s);
    return cs ? ui_list_tick(&cs->list) : TIMEOUT_BLOCK;
}

static void choice_panel(struct ui_screen *s, const struct ui_panel *p)
{
    struct choice_state *cs = choice_state(s);

    if (!cs)
    {
        lcd_set_viewport(p->vp);
        lcd_set_foreground(ui_theme->panel_bg);
        lcd_fillrect(0, 0, UI_PANEL_W, UI_PANEL_H);
        return;
    }
    tile_draw(p, cs->c->tile, 0);
}

static const struct ui_screen_ops choice_screen = {
    .name    = "settings-choice",
    .enter   = choice_enter,
    .leave   = choice_leave,
    .draw    = choice_draw,
    .input   = choice_input,
    .timeout = NULL,
    .tick    = choice_tick,
    .draw_into_panel = choice_panel,
};

/* -- Audiobooks: the speed prompt -------------------------------------------- */

/* A light full-screen prompt, not a list (photo audiobooks-speed.jpg):
 * the heading and the body at the left, and near the bottom a light-gray
 * rounded shelf holding a dark segmented control Slower | Normal |
 * Faster, the chosen segment blue. The wheel or PREV/NEXT moves the
 * segment; SELECT or MENU saves and returns (⚠️ the 7G may apply on the
 * move: owner round). The prompt and the control are shared
 * (setwidgets.h, P11). The segment lives in s->priv: no allocation. */
static const short sp_seg_lang[AB_SPEED_SEGS] = {
    LANG_IPODUI_SLOWER, LANG_IPODUI_NORMAL, LANG_IPODUI_FASTER };

static int sp_get(const struct ui_screen *s)
{
    return (int)(intptr_t)s->priv;
}

static int speed_enter(struct ui_screen *s, const void *arg)
{
    (void)arg;
    s->title = str(LANG_IPODUI_AUDIOBOOKS);
    s->priv = (void *)(intptr_t)speed_value();
    return 0;
}

static void speed_draw(struct ui_screen *s, unsigned dirty)
{
    if (dirty & UI_DIRTY_BODY)
    {
        ui_prompt_draw(LANG_IPODUI_AB_SPEED_HEADING, LANG_IPODUI_AB_SPEED_BODY);
        ui_seg_draw(sp_seg_lang, AB_SPEED_SEGS, sp_get(s), true);
    }
    else if (dirty & UI_DIRTY_BAND)
        ui_seg_draw(sp_seg_lang, AB_SPEED_SEGS, sp_get(s), false);
}

static void speed_commit(struct ui_screen *s)
{
    int v = sp_get(s);

    if (v == speed_value())
        return;
    global_settings.ipodui_ab_speed = v;
    fe_settings_save();
    ab_speed_changed();             /* applies at once to a playing book */
}

static enum ui_result speed_input(struct ui_screen *s,
                                  const struct ui_input *in)
{
    int v = sp_get(s), d = 0;

    switch (in->key)
    {
        case UI_KEY_WHEEL:
            d = in->wheel_steps;
            break;
        case UI_KEY_NEXT:
        case UI_KEY_PREV:
            if (!in->release || in->long_press)
                return UI_HANDLED;  /* a step on the release, no seek */
            d = in->key == UI_KEY_NEXT ? 1 : -1;
            break;
        case UI_KEY_SELECT:
        case UI_KEY_MENU:
            if (!in->release || in->long_press)
                return UI_HANDLED;
            speed_commit(s);
            return UI_POP;
        default:
            return UI_IGNORED;
    }
    v += d;
    v = v < 0 ? 0 : v >= AB_SPEED_SEGS ? AB_SPEED_SEGS - 1 : v;
    if (v != sp_get(s))
    {
        s->priv = (void *)(intptr_t)v;
        ui_invalidate_band(UI_SEG_Y, UI_SEG_H);
    }
    return UI_HANDLED;
}

static const struct ui_screen_ops speed_screen = {
    .name    = "settings-speed",
    .enter   = speed_enter,
    .leave   = NULL,
    .draw    = speed_draw,
    .input   = speed_input,
    .timeout = NULL,
};

/* -- the tree ---------------------------------------------------------------- */

static bool refresh(void);

/* a row opens 'target' (arg NULL: the label is passed as the title) */
#define ROW(target, arg, act, t) \
    { NULL, target, arg, NULL, act, &ui_preview_settings_tile, &t }
#define VALUE(act, t)   ROW(NULL, NULL, act, t)

/* -- Audiobooks: Playback Speed and Sort By (#59) ----------------------------- */

/* A short split-screen menu (the Date & Time pattern): Playback Speed
 * opens the prompt above, unchanged; Sort By is a blue inline value that
 * SELECT cycles, Title -> Author -> Title. Both rows show the book tile;
 * the captions follow their values. */
static void ab_refresh(void);

static struct ui_menu_item ab_items[] = {
    ROW(&speed_screen, NULL, NULL, t_ab_speed),
    VALUE(act_ab_sort, t_ab_sort),
};

static char ab_value[48];             /* "Sort By" UI_VALUE_SEP value */

static struct ui_menu ab_menu = {
    NULL, ab_items, ARRAYLEN(ab_items), true, false, ab_refresh
};

/* menu.c calls it on enter and before every full draw */
static void ab_refresh(void)
{
    ab_menu.title = str(LANG_IPODUI_AUDIOBOOKS);
    ab_items[0].label = str(LANG_IPODUI_AB_PLAYBACK_SPEED);
    snprintf(ab_value, sizeof(ab_value), "%s%c%s", str(LANG_IPODUI_SORT_BY),
             UI_VALUE_SEP, str(ab_sort_lang()));
    ab_items[1].label = ab_value;
}

#ifdef IPODUI_AUDIOPHILE   /* 0.9.0 (ipodvideo.h scope switch) */
/* -- Audiophile: High Sample Rate, Stereo Width, Hi-Res 128x (#270) -------- */

/* The Audiobooks pattern: a short split-screen menu, two inline values
 * (High Sample Rate, Hi-Res 128x) and one value list (Stereo Width) */
static void ap_refresh(void);

static struct ui_menu_item ap_items[] = {
    VALUE(act_hirate, t_ap_hirate),
    ROW(&choice_screen, &c_width, NULL, t_ap_width),
    VALUE(act_osr128, t_ap_osr128),
};

static char ap_value[48];             /* "High Sample Rate" UI_VALUE_SEP value */
static char ap_value128[48];          /* "Hi-Res 128x" UI_VALUE_SEP value */

static struct ui_menu ap_menu = {
    NULL, ap_items, ARRAYLEN(ap_items), true, false, ap_refresh
};

/* menu.c calls it on enter and before every full draw */
static void ap_refresh(void)
{
    ap_menu.title = str(LANG_IPODUI_AUDIOPHILE);
    snprintf(ap_value, sizeof(ap_value), "%s%c%s",
             str(LANG_IPODUI_AP_HIRATE), UI_VALUE_SEP, str(hirate_lang()));
    ap_items[0].label = ap_value;
    ap_items[1].label = str(LANG_IPODUI_AP_WIDTH);
    snprintf(ap_value128, sizeof(ap_value128), "%s%c%s",
             str(LANG_IPODUI_AP_OSR128), UI_VALUE_SEP, str(osr128_lang()));
    ap_items[2].label = ap_value128;
}
#endif

/* -- Night Mode: Off, On or Automatic, and its hours ----------------------- */

static void night_refresh(void);

static struct ui_menu_item night_items[] = {
    VALUE(act_night, t_night),
    ROW(&choice_screen, &c_night_from, NULL, t_night),
    ROW(&choice_screen, &c_night_until, NULL, t_night),
    VALUE(act_warm, t_night),
    ROW(&choice_screen, &c_night_vol, NULL, t_night),
    ROW(&choice_screen, &c_night_tint, NULL, t_tint),
};

static char night_value[6][48];

static struct ui_menu night_menu = {
    NULL, night_items, ARRAYLEN(night_items), true, false, night_refresh
};

static void night_refresh(void)
{
    char h[8];
    int i;

    night_menu.title = str(LANG_IPODUI_NIGHT);
    snprintf(night_value[0], sizeof(night_value[0]), "%s%c%s",
             str(LANG_IPODUI_NIGHT), UI_VALUE_SEP, str(night_lang()));
    snprintf(night_value[1], sizeof(night_value[1]), "%s%c%s",
             str(LANG_IPODUI_NIGHT_FROM), UI_VALUE_SEP,
             hour_label(night_from(), h, sizeof(h)));
    snprintf(night_value[2], sizeof(night_value[2]), "%s%c%s",
             str(LANG_IPODUI_NIGHT_UNTIL), UI_VALUE_SEP,
             hour_label(night_until(), h, sizeof(h)));
    snprintf(night_value[3], sizeof(night_value[3]), "%s%c%s",
             str(LANG_IPODUI_NIGHT_WARM), UI_VALUE_SEP,
             str(global_settings.ipodui_night_warm ? LANG_ON : LANG_OFF));
    snprintf(night_value[4], sizeof(night_value[4]), "%s%c%s",
             str(LANG_IPODUI_NIGHT_VOL), UI_VALUE_SEP,
             night_vol_label(night_vol(), h, sizeof(h)));
    snprintf(night_value[5], sizeof(night_value[5]), "%s%c%s",
             str(LANG_IPODUI_TINT), UI_VALUE_SEP,
             night_vol_label(night_tint(), h, sizeof(h)));
    for (i = 0; i < 6; i++)
        night_items[i].label = night_value[i];
}

/* -- Appearance: Theme, Accent Color, Cover Colors ------------------------- */

static void look_refresh(void);

static struct ui_menu_item look_items[] = {
    VALUE(act_theme, t_theme),
    ROW(&choice_screen, &c_accent, NULL, t_accent),
    VALUE(act_cover, t_cover),
    ROW(&ui_menu_screen, &night_menu, NULL, t_night),
    VALUE(act_format, t_format),
    VALUE(act_half, t_half),
    VALUE(act_batt_pct, t_batt),
    VALUE(act_notes, t_notes),
    VALUE(act_hold_light, t_light),
    VALUE(act_charge_light, t_light),
    ROW(&choice_screen, &c_tint, NULL, t_tint),
    VALUE(act_artists, t_artists),
    ROW(&choice_screen, &c_slide, NULL, t_slide),
    VALUE(act_slide_random, t_slide),
};

static char look_value[11][64];

static struct ui_menu look_menu = {
    NULL, look_items, ARRAYLEN(look_items), true, false, look_refresh
};

/* menu.c calls it on enter and before every full draw */
static void look_refresh(void)
{
    char h[8];

    look_menu.title = str(LANG_IPODUI_APPEARANCE);
    snprintf(look_value[0], sizeof(look_value[0]), "%s%c%s",
             str(LANG_IPODUI_THEME), UI_VALUE_SEP, str(theme_lang()));
    snprintf(look_value[1], sizeof(look_value[1]), "%s%c%s",
             str(LANG_IPODUI_COVER_COLOURS), UI_VALUE_SEP, str(cover_lang()));
    look_items[0].label = look_value[0];
    look_items[1].label = str(LANG_IPODUI_ACCENT);
    look_items[2].label = look_value[1];
    look_items[3].label = str(LANG_IPODUI_NIGHT);
    snprintf(look_value[2], sizeof(look_value[2]), "%s%c%s",
             str(LANG_IPODUI_FORMAT), UI_VALUE_SEP,
             str(global_settings.ipodui_format ? LANG_ON : LANG_OFF));
    look_items[4].label = look_value[2];
    snprintf(look_value[3], sizeof(look_value[3]), "%s%c%s",
             str(LANG_IPODUI_HALF_STARS), UI_VALUE_SEP,
             str(global_settings.ipodui_half_stars ? LANG_ON : LANG_OFF));
    look_items[5].label = look_value[3];
    snprintf(look_value[4], sizeof(look_value[4]), "%s%c%s",
             str(LANG_IPODUI_BATT_PCT), UI_VALUE_SEP,
             str(global_settings.ipodui_batt_pct ? LANG_ON : LANG_OFF));
    look_items[6].label = look_value[4];
    snprintf(look_value[5], sizeof(look_value[5]), "%s%c%s",
             str(LANG_IPODUI_NOTES), UI_VALUE_SEP,
             str(global_settings.ipodui_notes ? LANG_ON : LANG_OFF));
    look_items[7].label = look_value[5];
    snprintf(look_value[6], sizeof(look_value[6]), "%s%c%s",
             str(LANG_IPODUI_HOLD_LIGHT), UI_VALUE_SEP,
             str(hold_light() ? LANG_ON : LANG_OFF));
    look_items[8].label = look_value[6];
    snprintf(look_value[7], sizeof(look_value[7]), "%s%c%s",
             str(LANG_IPODUI_CHARGE_LIGHT), UI_VALUE_SEP,
             str(charge_light() ? LANG_ON : LANG_OFF));
    look_items[9].label = look_value[7];
    snprintf(look_value[8], sizeof(look_value[8]), "%s%c%s",
             str(LANG_IPODUI_TINT), UI_VALUE_SEP,
             night_vol_label(day_tint(), h, sizeof(h)));
    look_items[10].label = look_value[8];
    snprintf(look_value[9], sizeof(look_value[9]), "%s%c%s",
             str(LANG_IPODUI_ARTIST_COVERS), UI_VALUE_SEP,
             str(global_settings.ipodui_artist_covers ? LANG_ON : LANG_OFF));
    look_items[11].label = look_value[9];
    look_items[12].label = str(LANG_IPODUI_SLIDE_TIME);
    snprintf(look_value[10], sizeof(look_value[10]), "%s%c%s",
             str(LANG_IPODUI_SLIDE_RANDOM), UI_VALUE_SEP,
             str(global_settings.ipodui_slide_random ? LANG_ON : LANG_OFF));
    look_items[13].label = look_value[10];
}

/* -- Effects: Crossfeed, Mono Audio, Sound Check, Song Speed ---------------- */

static void fx_refresh(void);

static struct ui_menu_item fx_items[] = {
    ROW(&choice_screen, &c_cf, NULL, t_cf),
    VALUE(act_mono, t_mono),
    ROW(&choice_screen, &c_sc, NULL, t_sc),
#ifdef HAVE_PITCHCONTROL
    ROW(&choice_screen, &c_speed, NULL, t_speed),
#endif
    ROW(&choice_screen, &c_wide, NULL, t_wide),
    ROW(&choice_screen, &c_tape, NULL, t_tape),
};

static char fx_value[48];

static struct ui_menu fx_menu = {
    NULL, fx_items, ARRAYLEN(fx_items), true, false, fx_refresh
};

static void fx_refresh(void)
{
    fx_menu.title = str(LANG_IPODUI_EFFECTS);
    snprintf(fx_value, sizeof(fx_value), "%s%c%s", str(LANG_IPODUI_MONO),
             UI_VALUE_SEP, str(mono_on() ? LANG_ON : LANG_OFF));
    fx_items[0].label = str(LANG_IPODUI_CROSSFEED);
    fx_items[1].label = fx_value;
    fx_items[2].label = str(LANG_IPODUI_SOUND_CHECK);
#ifdef HAVE_PITCHCONTROL
    fx_items[3].label = str(LANG_IPODUI_SONG_SPEED);
#endif
    fx_items[ARRAYLEN(fx_items) - 2].label = str(LANG_IPODUI_WIDE);
    fx_items[ARRAYLEN(fx_items) - 1].label = str(LANG_IPODUI_TAPE);
}

static struct ui_menu_item items[] = {
    { NULL, &ui_about_screen, NULL, refresh, NULL, &ui_preview_capacity,
      NULL },                                           /* About */
    VALUE(act_shuffle, t_shuffle),
    VALUE(act_repeat, t_repeat),
    ROW(&ui_checklist_screen, UI_CHECKLIST_MAIN, NULL, t_main),
    ROW(&ui_checklist_screen, UI_CHECKLIST_MUSIC, NULL, t_music),
    ROW(&ui_vlimit_screen, NULL, NULL, t_volume),
    ROW(&choice_screen, &c_backlight, NULL, t_backl),
    ROW(&ui_brightness_screen, NULL, NULL, t_bright),
    ROW(&ui_menu_screen, &ab_menu, NULL, t_books),
    ROW(&ui_eq_screen, NULL, NULL, t_eq),
    VALUE(act_sound_check, t_sound),
#ifdef IPODUI_AUDIOPHILE   /* 0.9.0 (ipodvideo.h scope switch) */
    ROW(&ui_menu_screen, &ap_menu, NULL, t_audioph),    /* #270 */
#endif
    VALUE(act_clicker, t_clicker),
    ROW(&ui_datetime_menu_screen, NULL, NULL, t_date),
    VALUE(act_sort, t_sort),
    ROW(&ui_menu_screen, &look_menu, NULL, t_look),
    ROW(&ui_menu_screen, &fx_menu, NULL, t_effects),
    ROW(&choice_screen, &c_after, NULL, t_after),
    ROW(&choice_screen, &c_wheel, NULL, t_wheel),
    ROW(&choice_screen, &c_wake, NULL, t_wake),
    ROW(&choice_screen, &c_usb, NULL, t_usb),
    ROW(&choice_screen, &c_sleep, NULL, t_sleep),
    ROW(&ui_language_screen, NULL, NULL, t_language),
    VALUE(ui_tips_list, t_tips),
    ROW(&ui_legal_screen, NULL, NULL, t_legal),
    ROW(&ui_turnoff_screen, NULL, NULL, t_turnoff),
    ROW(&ui_restart_screen, NULL, NULL, t_restart),
    ROW(&ui_reset_screen, NULL, NULL, t_reset),
};

/* label ids, in the order of items[] */
static const short item_lang[ARRAYLEN(items)] = {
    LANG_IPODUI_ABOUT, LANG_SHUFFLE, LANG_REPEAT, LANG_IPODUI_MAIN_MENU,
    LANG_IPODUI_MUSIC_MENU, LANG_IPODUI_VOLUME_LIMIT, LANG_BACKLIGHT,
    LANG_IPODUI_BRIGHTNESS, LANG_IPODUI_AUDIOBOOKS, LANG_IPODUI_EQ,
    LANG_IPODUI_SOUND_CHECK,
#ifdef IPODUI_AUDIOPHILE
    LANG_IPODUI_AUDIOPHILE,
#endif
    LANG_IPODUI_CLICKER, LANG_IPODUI_DATE_TIME,
    LANG_IPODUI_SORT_BY, LANG_IPODUI_APPEARANCE, LANG_IPODUI_EFFECTS,
    LANG_IPODUI_AFTER_ALBUM, LANG_IPODUI_WHEEL, LANG_IPODUI_WAKE,
    LANG_IPODUI_USB_MODE, LANG_IPODUI_X_SLEEP_TIMER, LANG_LANGUAGE,
    LANG_IPODUI_TIPS, LANG_IPODUI_LEGAL,
    LANG_IPODUI_TURN_OFF,
    LANG_IPODUI_NEWSW_RESTART,
    LANG_IPODUI_RESET_SETTINGS,
};

/* the rows with an inline value, and its LANG id now */
static const struct {
    unsigned char item;
    int (*value)(void);
} value_rows[] = {
    { 1, shuffle_lang }, { 2, repeat_lang }, { 10, sound_check_lang },
#ifdef IPODUI_AUDIOPHILE
    { 12, clicker_lang }, { 14, sort_lang },
#else
    { 11, clicker_lang }, { 13, sort_lang },
#endif
};
#define VALUE_LEN 48
static char value_label[ARRAYLEN(value_rows)][VALUE_LEN];

struct ui_menu ui_settings_menu = {
    NULL, items, ARRAYLEN(items), true, false, NULL
};

/* Composes the value rows' labels ("Name" UI_VALUE_SEP "Value"). menu.c
 * calls the first item's visible() whenever it rebuilds its rows (enter,
 * every full draw), so this doubles as that item's visible() and always
 * says yes. */
static bool refresh(void)
{
    unsigned i;

#ifdef IPODUI_MODULES
    mod_warm(MOD_SETTINGS);             /* #106: Legal, Date & Time, the
                                         * checklists load behind the list */
#endif
    for (i = 0; i < ARRAYLEN(value_rows); i++)
    {
        snprintf(value_label[i], VALUE_LEN, "%s%c%s",
                 str(item_lang[value_rows[i].item]), UI_VALUE_SEP,
                 str(value_rows[i].value()));
        items[value_rows[i].item].label = value_label[i];
    }
    return true;
}

/* -- Quick Menu (SELECT and MENU together) ------------------------------ */

static void quick_refresh(void);

static struct ui_menu_item quick_items[] = {
    ROW(&ui_brightness_screen, NULL, NULL, t_bright),
    VALUE(act_shuffle_now, t_shuffle),
    VALUE(act_repeat, t_repeat),
    VALUE(act_night, t_night),
    VALUE(act_theme, t_theme),
    ROW(&ui_eq_screen, NULL, NULL, t_eq),
    ROW(&choice_screen, &c_cf, NULL, t_cf),
#ifdef HAVE_PITCHCONTROL
    ROW(&choice_screen, &c_speed, NULL, t_speed),
#endif
    ROW(&choice_screen, &c_backlight, NULL, t_backl),
    VALUE(act_clicker, t_clicker),
    /* append only: a tile is saved as its row, and 15 is the last */
    ROW(&choice_screen, &c_accent, NULL, t_accent),
    VALUE(act_cover, t_cover),
    VALUE(act_sound_check, t_sound),
    VALUE(act_mono, t_mono),
    VALUE(act_batt_pct, t_batt),
    /* not in the menu, only on the Control Center's second page, whose tiles
     * are saved as bits: append only too */
    ROW(&choice_screen, &c_wide, NULL, t_wide),
    ROW(&choice_screen, &c_tape, NULL, t_tape),
    ROW(&choice_screen, &c_wake, NULL, t_wake),
    ROW(&choice_screen, &c_usb, NULL, t_usb),
    ROW(&choice_screen, &c_wheel, NULL, t_wheel),
    ROW(&ui_vlimit_screen, NULL, NULL, t_volume),
    VALUE(act_format, t_format),
    VALUE(act_half, t_half),
    VALUE(act_notes, t_notes),
    VALUE(act_warm, t_night),
    ROW(&choice_screen, &c_sleep, NULL, t_sleep),
};
#define QUICK_MORE  11                  /* those */
#define QUICK_LIST  ((int)ARRAYLEN(quick_items) - QUICK_MORE)
_Static_assert(ARRAYLEN(quick_items) - QUICK_MORE <= 15,
               "a tile's row has 4 bits");
_Static_assert(ARRAYLEN(quick_items) <= 26, "settings_list.c: the limit");
_Static_assert(UI_QUICK_PAGE2_DEFAULT == 0x63140,
               "settings_list.c: ipodui control page");

static int mono_lang(void)
{
    return mono_on() ? LANG_ON : LANG_OFF;
}

static int batt_pct_lang(void)
{
    return global_settings.ipodui_batt_pct ? LANG_ON : LANG_OFF;
}

static int format_lang(void)
{
    return global_settings.ipodui_format ? LANG_ON : LANG_OFF;
}

static int half_lang(void)
{
    return global_settings.ipodui_half_stars ? LANG_ON : LANG_OFF;
}

static int notes_lang(void)
{
    return global_settings.ipodui_notes ? LANG_ON : LANG_OFF;
}

static int warm_lang(void)
{
    return global_settings.ipodui_night_warm ? LANG_ON : LANG_OFF;
}

static const struct {
    short name;
    int (*value)(void);
} quick_rows[ARRAYLEN(quick_items)] = {
    { LANG_IPODUI_BRIGHTNESS, NULL },
    { LANG_SHUFFLE, shuffle_now_lang },
    { LANG_REPEAT, repeat_lang },
    { LANG_IPODUI_NIGHT, night_lang },
    { LANG_IPODUI_THEME, theme_lang },
    { LANG_IPODUI_EQ, NULL },
    { LANG_IPODUI_CROSSFEED, NULL },
#ifdef HAVE_PITCHCONTROL
    { LANG_IPODUI_SONG_SPEED, NULL },
#endif
    { LANG_BACKLIGHT, NULL },
    { LANG_IPODUI_CLICKER, clicker_lang },
    { LANG_IPODUI_ACCENT, NULL },
    { LANG_IPODUI_COVER_COLOURS, cover_lang },
    { LANG_IPODUI_SOUND_CHECK, sound_check_lang },
    { LANG_IPODUI_MONO, mono_lang },
    { LANG_IPODUI_BATT_PCT, batt_pct_lang },
    { LANG_IPODUI_WIDE, NULL },
    { LANG_IPODUI_TAPE, NULL },
    { LANG_IPODUI_WAKE, NULL },
    { LANG_IPODUI_USB_MODE, NULL },
    { LANG_IPODUI_WHEEL, NULL },
    { LANG_IPODUI_VOLUME_LIMIT, NULL },
    { LANG_IPODUI_FORMAT, format_lang },
    { LANG_IPODUI_HALF_STARS, half_lang },
    { LANG_IPODUI_NOTES, notes_lang },
    { LANG_IPODUI_NIGHT_WARM, warm_lang },
    { LANG_IPODUI_X_SLEEP_TIMER, NULL },
};

static char quick_label[ARRAYLEN(quick_items) - QUICK_MORE][VALUE_LEN];

static struct ui_menu quick_menu = {
    NULL, quick_items, ARRAYLEN(quick_items) - QUICK_MORE, true, false,
    quick_refresh
};

static void quick_refresh(void)
{
    int i;

    quick_menu.title = str(LANG_IPODUI_QUICK);
    for (i = 0; i < QUICK_LIST; i++)
    {
        if (quick_rows[i].value)
            snprintf(quick_label[i], VALUE_LEN, "%s%c%s",
                     str(quick_rows[i].name), UI_VALUE_SEP,
                     str(quick_rows[i].value()));
        else
            strlcpy(quick_label[i], str(quick_rows[i].name), VALUE_LEN);
        quick_items[i].label = quick_label[i];
    }
}

/* -- the rows the Control Center shows as tiles (control.c) -- */

int ui_quick_rows(void)
{
    return QUICK_LIST;
}

int ui_quick_all(void)
{
    return ARRAYLEN(quick_rows);
}

bool ui_quick_add(const struct ui_menu_item *it)
{
    unsigned i;

    if (it >= quick_items && it < quick_items + ARRAYLEN(quick_items))
        return false;                   /* the Control Center is below */
    for (i = 0; i < ARRAYLEN(quick_items); i++)
        if (it->target ? (it->target == quick_items[i].target
                          && it->arg == quick_items[i].arg)
                         || (it->arg == &night_menu && i == UI_QUICK_NIGHT)
                       : it->action && (it->action == quick_items[i].action
                          || (it->action == act_shuffle
                              && i == UI_QUICK_SHUFFLE)))
            return ui_push(&ui_control_screen,
                           (void *)(intptr_t)(i + 1)) >= 0;
    return false;
}

const char *ui_quick_row(enum ui_quick row, const char **value)
{
    static char now[24];

    *value = quick_rows[row].value ? str(quick_rows[row].value()) : NULL;
    if (quick_items[row].target == &choice_screen)
    {
        const struct set_choice *c = quick_items[row].arg;

        *value = c->label(c->get(), now, sizeof(now));
    }
    return str(quick_rows[row].name);
}

void ui_quick_act(enum ui_quick row)
{
    if (quick_items[row].action)
        quick_items[row].action();
    else if (quick_items[row].target)
        ui_push(quick_items[row].target, quick_items[row].arg);
}

void ui_quick_list(void)
{
    quick_refresh();
    ui_push(&ui_menu_screen, &quick_menu);
}

/* Not over a screen that has the whole player to itself, nor over itself */
void ui_quick_open(const struct ui_screen *s)
{
    static const char *const no[] = {
        "tips", "lock", "lockset", "vlimit", "alarm-ring", "sdk", "game",
        "sys-charging", "sys-update", "devloader", "reset", "legal",
        "moderr", "newsw", "restart", "brightness",
        "control",
    };
    unsigned i;

#ifdef HAVE_BCMFW_VIDEO
    if (!strcmp(s->ops->name, "video"))
    {
        ui_video_quick();
        return;
    }
#endif
    for (i = 0; i < ARRAYLEN(no); i++)
        if (!strcmp(s->ops->name, no[i]))
            return;
    if (s->title && s->title == quick_menu.title)
        return;
    UPDATE_TRACE("quick settings over %s", s->ops->name);
    ui_push(&ui_control_screen, NULL);
}

void ui_settings_init(void)
{
    unsigned i;

    ui_settings_menu.title = str(LANG_SETTINGS);
    for (i = 0; i < ARRAYLEN(items); i++)
        items[i].label = str(item_lang[i]);
    refresh();
    ab_refresh();
    look_refresh();
    fx_refresh();
#ifdef IPODUI_AUDIOPHILE
    ap_refresh();
#endif
    /* the saved Sort By, before any books list opens (#59) */
    lib_set_book_order(global_settings.ipodui_ab_sort);
    lib_set_album_order(global_settings.ipodui_album_order);
    lib_set_song_order(global_settings.ipodui_song_order);
    lib_set_show_order(global_settings.ipodui_show_order);
}
