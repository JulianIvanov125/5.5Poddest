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
 * iPod UI shell: After an Album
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

/* Settings > After an Album: what an album that was started on its own goes
 * on with at its end, Repeat being off: nothing, one of the Smart Mixes, or
 * the mix of its last song, without that song. A list of anything else just
 * ends. The idea is RockWheel's.
 *
 * The end is the audio thread's (audio_list_ended, playback.c); the mix is
 * begun here, by the UI thread, once the music has stopped.
 *
 * Trace: after album mode=<1|2> rc=<n> */
#include "config.h"
#include <stdlib.h>
#include "system.h"
#include "kernel.h"
#include "audio.h"
#include "playback.h"
#include "playlist.h"
#include "settings.h"
#include "ipodui/ipodui.h"
#include "ipodui/anim.h"        /* UPDATE_TRACE */
#include "ipodui/library.h"
#include "ipodui/sleepend.h"
#include "ipodui/afteralbum.h"
#include "ipodui/screens/screens.h"

/* A stop seen later than this is left alone: music that comes long after
 * the silence did would startle */
#define LATEST  (3 * HZ)

static int random_mix(void)
{
    static struct lib_mix m[LIB_MIX_MAX];
    int n = ui_mixes_shown(m);

    return n > 0 ? lib_mix_play(&m[rand() % n]) : -1;
}

void ui_afteralbum_poll(void)
{
    int last = audio_list_ended, mode = global_settings.ipodui_after_album;
    int rc;

    if (last == 0)
        return;
    if (audio_status() && TIME_BEFORE(current_tick,
                                      audio_list_ended_at + LATEST))
        return;                         /* still stopping */
    audio_list_ended = 0;
    if (mode == UI_AFTER_STOP || audio_status()
        || global_settings.repeat_mode != REPEAT_OFF
        || ui_sleepend_armed() || !lib_queue_is_album()
        || TIME_AFTER(current_tick, audio_list_ended_at + LATEST))
        return;
    rc = mode == UI_AFTER_RANDOM ? random_mix() : lib_mix_after(last - 1);
    UPDATE_TRACE("after album mode=%d rc=%d", mode, rc);
    (void)rc;
}

int ui_afteralbum_wait(void)
{
    if (audio_list_ended)
        return HZ / 10;
    if (global_settings.ipodui_after_album == UI_AFTER_STOP
        || global_settings.repeat_mode != REPEAT_OFF
        || !(audio_status() & AUDIO_STATUS_PLAY)
        || playlist_get_display_index() < playlist_amount()
        || !lib_queue_is_album())
        return -1;
    return HZ;
}
