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
/* The USB DAC's rules, pure (tests/usbdac): the ring between the USB
 * interrupt (the CPU, the only writer of wr) and the mixer (the COP in
 * layout A, the only writer of rd), the rate asked of the computer, and its
 * volume. After RockWheel's usb_audio.c by Sergei Sarkisian and others
 * (GPL), written anew.
 *
 * A packet a millisecond. The slot at wr is the one the controller fills,
 * the one before rd is the one that plays, so the ring is full two short of
 * its size: neither is ever the other. */
#ifndef USB_DAC_CORE_H
#define USB_DAC_CORE_H

#include <stdint.h>
#include <stdbool.h>

#define DAC_SLOTS       32
#define DAC_FILL        16      /* kept queued: 16 ms */
#define DAC_LOW         5       /* below: a packet is queued twice */
#define DAC_MPS         200     /* 48 kHz and a sample or two more */
#define DAC_SLOT_SIZE   208     /* whole cache lines */
#define DAC_FB_PACKETS  32      /* a new rate each so many packets */

struct dac_ring
{
    volatile uint32_t wr, rd;
    volatile uint32_t len[DAC_SLOTS];
};

static inline int dac_filled(const struct dac_ring *r)
{
    return (r->wr - r->rd) % DAC_SLOTS;
}

/* The CPU: the packet in slot wr, len bytes, is to play. False: no room,
 * the slot is to be filled again */
static inline bool dac_queue(struct dac_ring *r, uint32_t len)
{
    if (dac_filled(r) >= DAC_SLOTS - 2)
        return false;
    r->len[r->wr] = len;
    r->wr = (r->wr + 1) % DAC_SLOTS;
    return true;
}

/* The mixer: the next slot to play, -1: none */
static inline int dac_take(struct dac_ring *r, uint32_t *len)
{
    int s = r->rd;

    if (r->rd == r->wr)
        return -1;
    *len = r->len[s];
    r->rd = (s + 1) % DAC_SLOTS;
    return s;
}

/* Samples a millisecond to ask for, 16.16: the rate's own, corrected by how
 * far the ring was from DAC_FILL over n packets (sum); a packet too many is
 * gone in about 0.2 s. At most a sample more or less. */
static inline uint32_t dac_feedback(uint32_t rate, int32_t sum, int n)
{
    int32_t d = n > 0 ? sum * (65536 / 4) / n : 0;

    if (d > 65536)
        d = 65536;
    if (d < -65536)
        d = -65536;
    return (uint32_t)((uint64_t)rate * 65536 / 1000) - d;
}

/* The value as the bus carries it: 16.16 in four bytes at high speed, 10.14
 * in three at full speed. Returns the bytes */
static inline int dac_fb_encode(uint8_t *p, uint32_t v, bool high_speed)
{
    if (!high_speed)
        v >>= 2;
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
    return high_speed ? 4 : 3;
}

/* The computer's volume, 1/256 dB, to the mixer's factor (0x10000: as it
 * is). It only ever takes away from the player's own volume. */
#define DAC_VOL_MIN     (-64 * 256)
static inline uint32_t dac_amp(int vol)
{
    const int oct = 1541;               /* 6.0206 dB */
    int n, rest;

    if (vol >= 0)
        return 0x10000;
    if (vol <= DAC_VOL_MIN)
        return 0;
    n = -vol / oct;
    rest = -vol % oct;                  /* a straight line in the octave */
    return (0x10000u - 0x8000u * rest / oct) >> n;
}

#endif /* USB_DAC_CORE_H */
