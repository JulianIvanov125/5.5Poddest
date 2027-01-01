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
#ifndef IPODUI_EQFILE_CORE_H
#define IPODUI_EQFILE_CORE_H

#include <stdbool.h>
#include "eq.h"

/* An EQ from a text file, one filter a line, as AutoEq's "ParametricEQ.txt"
 * and Equalizer APO have it:
 *   Preamp: -6.2 dB
 *   Filter 1: ON PK Fc 105 Hz Gain 2.5 dB Q 0.70
 * PK (PEQ), LSC (LS, LSQ) and HSC (HS, HSQ) filters are taken, the first
 * EQ_NUM_BANDS that are ON. Pure code: no file, no allocation. */
struct eqfile {
    struct eq_band_setting band[EQ_NUM_BANDS];  /* 0.1 dB, Q x 10 */
    int bands;                  /* taken */
    int left_out;               /* filters that weren't */
    int precut;                 /* 0.1 dB, >= 0 */
};
#define EQFILE_GAIN_MAX 240     /* 0.1 dB; more is taken as this */

void eqfile_start(struct eqfile *f);
/* One line, without its end; any other line is passed over */
void eqfile_line(struct eqfile *f, const char *line);
/* After the last line. False: no filter in it. The precut is the file's, but
 * at least the largest boost, so the EQ never goes over the volume limit. */
bool eqfile_end(struct eqfile *f);

/* A file's name as listed: without ".txt" and AutoEq's " ParametricEQ" */
void eqfile_shown(const char *file, char *buf, int len);

/* The 10 Bands EQ, whole dB a band (-EQTEN_MAX..EQTEN_MAX) at 32 Hz to
 * 16 kHz, as its setting's text "0 3 -2 ..."; what isn't there is 0 */
#define EQTEN_MAX       12
#define EQTEN_TEXT_LEN  48
void eqten_parse(const char *text, signed char *gain);
void eqten_format(const signed char *gain, char *buf, int len);
/* Each band's frequency and width, as the text "32 7 64 14 ..." (Hz, Q x
 * 10); empty or not a whole one: the octaves. Frequencies rise. */
#define EQTEN_AT_LEN    96
#define EQTEN_Q_MIN     3
#define EQTEN_Q_MAX     60
struct eqten_at {
    unsigned short hz[EQ_NUM_BANDS];
    unsigned char q[EQ_NUM_BANDS];
};
void eqten_at_octaves(struct eqten_at *at);
void eqten_at_parse(const char *text, struct eqten_at *at);
void eqten_at_format(const struct eqten_at *at, char *buf, int len);
/* The next frequency (d: 1 up, -1 down) of band i, short of its neighbours */
int eqten_hz_step(const struct eqten_at *at, int i, int d);
/* 0.1 dB to take off first: the largest boost, and where bands were moved
 * together or widened, what they add up to */
int eqten_precut(const signed char *gain, const struct eqten_at *at);

#endif /* IPODUI_EQFILE_CORE_H */
