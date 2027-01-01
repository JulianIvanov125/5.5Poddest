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

/* Sleep Timer > End of Song: the music pauses when the song that plays
 * ends, and the iPod sleeps a minute later. A book or podcast with
 * chapters stops at the end of the chapter. The song's end is the audio
 * thread's (audio_stop_after, playback.c), to the sample; a chapter's is
 * looked for here. A seek past the chapter's end takes the next one.
 *
 * Trace: sleepend arm end=<ms, 0: the song's>, sleepend stop */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "audio.h"
#include "playback.h"
#include "powermgmt.h"
#include "lang.h"
#include "ipodui/anim.h"        /* UPDATE_TRACE */
#include "ipodui/np_playback.h"
#include "ipodui/np_scrub.h"
#include "ipodui/sleepend.h"

enum { NOT, SONG, CHAPTER, STOPPED };
static int state;
static unsigned long end;               /* the chapter's, in the file */
static uint32_t track;

static bool playing(void)
{
    return (audio_status() & (AUDIO_STATUS_PLAY | AUDIO_STATUS_PAUSE))
           == AUDIO_STATUS_PLAY;
}

/* The end of the chapter at the playing place, or 0: the file's */
static bool look(bool *book)
{
    static struct np_track t;
    const struct np_chapters *ch;
    unsigned long at;
    int i, tries;

    for (tries = 0; tries < 20; tries++)
    {
        enum np_snap s = np_pb_snapshot_ram(&t);

        if (s == NP_SNAP_NONE)
            return false;
        if (s == NP_SNAP_OK)
            break;
        sleep(1);
    }
    if (tries == 20)
        return false;
    track = t.track_id;
    *book = t.is_audiobook;
    end = 0;
    /* the files of a book of many are its chapters */
    ch = t.scrub.sub.count > 0 ? &t.scrub.sub
         : t.queue_count > 1 && t.book.active ? NULL : &t.scrub.ch;
    if (!t.is_audiobook || !ch || ch->count <= 0)
        return true;
    at = np_pb_elapsed_ms();
    i = np_chapter_at(ch, at, NULL);
    if (i >= 0 && i + 1 < ch->count && np_chapter_start(ch, i + 1) > at)
        end = np_chapter_start(ch, i + 1);
    return true;
}

bool ui_sleepend_arm(void)
{
    bool book;

    ui_sleepend_cancel();
    if (!look(&book))
        return false;
    set_sleeptimer_duration(0);
    state = end ? CHAPTER : SONG;
    audio_stop_after = state == SONG;
    UPDATE_TRACE("sleepend arm end=%lu", end);
    return true;
}

void ui_sleepend_cancel(void)
{
    audio_stop_after = false;
    state = NOT;
}

bool ui_sleepend_armed(void)
{
    return state == SONG || state == CHAPTER;
}

int ui_sleepend_lang(void)
{
    static uint32_t of;
    static bool book;

    if (of != np_pb_track() && look(&book))
        of = np_pb_track();
    return book ? LANG_IPODUI_X_SLEEP_CHAPTER : LANG_IPODUI_X_SLEEP_SONG;
}

static void stopped(void)
{
    audio_stop_after = false;
    state = STOPPED;
    set_sleeptimer_duration(1);
    UPDATE_TRACE("sleepend stop at=%lu", np_pb_elapsed_ms());
}

void ui_sleepend_poll(void)
{
    unsigned long at;
    bool book;

    switch (state)
    {
    case SONG:
        if (!audio_stop_after || !(audio_status() & AUDIO_STATUS_PLAY))
            stopped();
        break;
    case CHAPTER:
        if (!(audio_status() & AUDIO_STATUS_PLAY))
            stopped();
        else if (track != np_pb_track())
            ui_sleepend_arm();          /* another song or book */
        else if (playing() && (at = np_pb_elapsed_ms()) >= end)
        {
            if (at > end + 3000 && look(&book))     /* a seek */
            {
                state = end ? CHAPTER : SONG;
                audio_stop_after = state == SONG;
                break;
            }
            audio_pause();
            stopped();
        }
        break;
    case STOPPED:
        if (!get_sleep_timer_active())
            state = NOT;
        else if (playing())             /* started again: awake */
        {
            set_sleeptimer_duration(0);
            state = NOT;
        }
        break;
    }
}

int ui_sleepend_wait(void)
{
    unsigned long at;

    if (state == NOT)
        return -1;
    if (state != CHAPTER || !playing())
        return HZ;
    at = np_pb_elapsed_ms();
    /* half of what is left: the speed may not be 1 */
    return at >= end ? 1
           : (int)MAX(MIN((end - at) / 2 / (1000 / HZ), 5 * HZ), HZ / 20);
}
