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
/* The USB DAC: the player as a computer's sound card (USB Audio Class 1,
 * 16-bit stereo at 44.1 and 48 kHz), sound on the headphones. Alone on the
 * bus, chosen when the cable is connected (usb.h usb_ask_answer()). */
#ifndef USB_DAC_H
#define USB_DAC_H

#include <stdint.h>
#include <stdbool.h>

struct usb_dac_stats
{
    uint32_t packets;   /* this stream's */
    uint32_t errors;    /* packets lost on the bus */
    uint32_t dropped;   /* the ring was full */
    uint32_t repeats;   /* packets queued twice, the ring nearly empty */
    uint32_t dry;       /* times it ran dry: heard */
    uint32_t unarmed;   /* the controller took no buffer */
    int fill_min, fill_max;
};

/* the rate that plays, 0: the computer sends nothing */
unsigned int usb_dac_rate(void);
void usb_dac_get_stats(struct usb_dac_stats *out);

#ifndef SIMULATOR
extern struct usb_class_driver usb_cdrv_dac;
#endif

#endif /* USB_DAC_H */
