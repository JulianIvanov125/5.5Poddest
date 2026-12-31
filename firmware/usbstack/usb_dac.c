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
 * Copyright (C) 2010 by Amaury Pouly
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
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "string.h"
#include "timeout.h"
#include "xcore.h"
#include "pcm_mixer.h"
#include "usb_ch9.h"
#include "usb_core.h"
#include "usb_drv.h"
#include "usb_class_driver.h"
#include "usb_audio_def.h"
#include "usb_dac_core.h"
#include "usb_dac.h"

/* The endpoints, the feedback and its timing are RockWheel's usb_audio.c
 * (Sergei Sarkisian and others, after Rockbox's by Dana Conrad), which works
 * on this controller with macOS. Here no DSP runs in the interrupt: the
 * packets are received where they are played from, uncached, as the mixer
 * may run on the COP and the controller sees no cache. The codec's own
 * equalizer and volume apply. */

static const uint32_t rates[] = { 44100, 48000 };
#define RATES   ((int)ARRAYLEN(rates))

enum { ID_IN = 1, ID_VOLUME, ID_OUT };

static struct usb_class_driver_ep_allocation ep_allocs[2] = {
    { .type = USB_ENDPOINT_XFER_ISOC, .dir = DIR_OUT, .mps = DAC_MPS },
    { .type = USB_ENDPOINT_XFER_ISOC, .dir = DIR_IN, .mps = 4 },
};
#define EP_OUT  (ep_allocs[0].ep)
#define EP_FB   (ep_allocs[1].ep)

/* The stream. The USB thread moves it, but for FILLING to STARTING (the
 * transfer's interrupt) and PLAYING to FILLING (the mixer, run dry). */
enum { OFF, FILLING, STARTING, PLAYING };
static volatile int stream XCORE_BSS;
static struct dac_ring ring XCORE_BSS;
static uint8_t slots[DAC_SLOTS][DAC_SLOT_SIZE] XCORE_BSS
    __attribute__((aligned(16)));
static uint8_t fb_buf[16] XCORE_BSS __attribute__((aligned(16)));
static volatile uint32_t dry XCORE_BSS;

static int if_ac;
static uint32_t rate = 44100;
static int alt;
static int host_vol;                    /* 1/256 dB, 0 at most */
static bool host_mute;
static struct usb_dac_stats st;

static volatile bool unarmed, fb_pending;
static int fb_n, fb_skipped, start_wait;
static int32_t fb_sum;
static struct timeout watch;

/* what the player's own sound had */
static unsigned int was_rate;
#ifdef HAVE_PCM_24BIT_OUT
static int was_depth;
#endif

#define EV_FILLED   1       /* notify_event(): enough queued */
#define FB_PATIENCE 8       /* a rate not collected so often: a new one */
#define WATCH_TICKS (HZ / 50)

/* The mixer (the COP in layout A): only ring.rd, stream and dry are written */
static void get_more(const void **start, size_t *size)
{
    uint32_t len;
    int s = dac_take(&ring, &len);

    if (s < 0)
    {
        if (stream == PLAYING)
        {
            dry++;
            stream = FILLING;
        }
        *start = NULL;
        *size = 0;
        return;
    }
    *start = slots[s];
    *size = len;
}

/* -- the interrupt ------------------------------------------------------ */

static void arm(void)
{
    unarmed = usb_drv_recv_nonblocking(EP_OUT, slots[ring.wr], DAC_MPS) < 0;
    if (unarmed)
        st.unarmed++;
}

static void feedback(void)
{
    int filled = dac_filled(&ring);

    if (stream == PLAYING)
    {
        fb_sum += filled - DAC_FILL;
        st.fill_min = MIN(st.fill_min, filled);
        st.fill_max = MAX(st.fill_max, filled);
    }
    if (++fb_n < DAC_FB_PACKETS)
        return;
    uint32_t v = dac_feedback(rate, fb_sum, fb_n);
    fb_n = 0;
    fb_sum = 0;
    if (fb_pending && ++fb_skipped < FB_PATIENCE)
        return;
    fb_skipped = 0;
    int n = dac_fb_encode(fb_buf, v, usb_drv_port_speed());
    fb_pending = true;
    if (usb_drv_send_nonblocking(EP_FB, fb_buf, n) < 0)
        fb_pending = false;
}

static bool dac_fast_complete(int ep, int dir, int status, int length)
{
    (void)ep;
    if (dir != USB_DIR_OUT)
    {
        fb_pending = false;
        return true;
    }
    if (stream == OFF)
        return true;
    st.packets++;
    length &= ~3;
    if (status || length <= 0 || length > DAC_MPS)
    {
        if (status)
            st.errors++;
    }
    else
    {
        int s = ring.wr;

        if (!dac_queue(&ring, length))
            st.dropped++;
        else if (stream == PLAYING && dac_filled(&ring) < DAC_LOW)
        {
            /* A lost packet is never sent again and leaves the ring a
             * millisecond shorter; one heard twice isn't noticed, a ring
             * run dry is */
            memcpy(slots[ring.wr], slots[s], length);
            if (dac_queue(&ring, length))
                st.repeats++;
        }
    }
    arm();
    /* the thread starts the mixer (it may have to wake the codec); asked
     * again should its queue have lost it */
    if ((stream == FILLING && dac_filled(&ring) >= DAC_FILL) ||
        (stream == STARTING && ++start_wait >= 256))
    {
        start_wait = 0;
        stream = STARTING;
        usb_signal_class_notify(USB_DRIVER_DAC, EV_FILLED);
    }
    feedback();
    return true;
}

/* the tick: an endpoint without a buffer has no interrupt to get one */
static int watch_cb(struct timeout *tmo)
{
    (void)tmo;
    if (stream == OFF)
        return 0;
    if (unarmed)
        arm();
    return WATCH_TICKS;
}

/* -- the USB thread ----------------------------------------------------- */

static void set_amplitude(void)
{
    mixer_channel_set_amplitude(PCM_MIXER_CHAN_USBAUDIO,
                                host_mute ? MIX_AMP_MUTE : dac_amp(host_vol));
}

static void stream_stop(void)
{
    if (stream == OFF)
        return;
    timeout_cancel(&watch);
    mixer_channel_stop(PCM_MIXER_CHAN_USBAUDIO);
    stream = OFF;
    usb_drv_reset_endpoint(EP_OUT, false);
    usb_drv_reset_endpoint(EP_FB, true);
    mixer_set_frequency(was_rate);
#ifdef HAVE_PCM_24BIT_OUT
    mixer_set_depth(was_depth);
#endif
    cpu_boost(false);
}

static void stream_start(void)
{
    stream_stop();
    cpu_boost(true);
    was_rate = mixer_get_frequency();
#ifdef HAVE_PCM_24BIT_OUT
    was_depth = mixer_get_depth();
    mixer_set_depth(16);
#endif
    mixer_set_frequency(rate);
    set_amplitude();
    memset(&st, 0, sizeof(st));
    st.fill_min = DAC_SLOTS;
    dry = 0;
    ring.wr = ring.rd = 0;
    fb_n = fb_skipped = start_wait = 0;
    fb_sum = 0;
    fb_pending = false;

    int oldlevel = disable_irq_save();
    stream = FILLING;
    arm();
    restore_irq(oldlevel);
    timeout_register(&watch, watch_cb, WATCH_TICKS, 0);
}

static void dac_notify(intptr_t data)
{
    static const struct mixer_play_cbs cbs = { .get_more = get_more };

    if (data != EV_FILLED || stream != STARTING)
        return;
    stream = PLAYING;
    mixer_channel_play_data(PCM_MIXER_CHAN_USBAUDIO, &cbs, NULL, 0);
}

unsigned int usb_dac_rate(void)
{
    return stream == PLAYING ? rate : 0;
}

void usb_dac_get_stats(struct usb_dac_stats *out)
{
    int oldlevel = disable_irq_save();
    *out = st;
    restore_irq(oldlevel);
    out->dry = dry;
}

/* -- descriptors and requests ------------------------------------------- */

static int dac_set_first_interface(int interface)
{
    if_ac = interface;
    return interface + 2;
}

static uint8_t *put(uint8_t *p, const uint8_t *d)
{
    memcpy(p, d, d[0]);
    return p + d[0];
}

static int dac_get_config_descriptor(unsigned char *dest, int max_packet_size)
{
    /* one packet a millisecond: 8 microframes at high speed */
    const uint8_t interval = usb_drv_port_speed() ? 4 : 1;
    uint8_t *p = dest;

    (void)max_packet_size;
    /* the control interface: stream in, mute and volume, headphones */
    p = put(p, (const uint8_t[]){ 9, USB_DT_INTERFACE, if_ac, 0, 0,
            USB_CLASS_AUDIO, USB_SUBCLASS_AUDIO_CONTROL, 0, 0 });
    p = put(p, (const uint8_t[]){ 9, USB_DT_CS_INTERFACE, USB_AC_HEADER,
            0x00, 0x01, 9 + 12 + 10 + 9, 0, 1, if_ac + 1 });
    p = put(p, (const uint8_t[]){ 12, USB_DT_CS_INTERFACE,
            USB_AC_INPUT_TERMINAL, ID_IN, USB_AC_TERMINAL_STREAMING & 0xff,
            USB_AC_TERMINAL_STREAMING >> 8, 0, 2,
            USB_AC_CHANNELS_LEFT_RIGHT_FRONT, 0, 0, 0 });
    p = put(p, (const uint8_t[]){ 10, USB_DT_CS_INTERFACE,
            USB_AC_FEATURE_UNIT, ID_VOLUME, ID_IN, 1,
            USB_AC_FU_MUTE | USB_AC_FU_VOLUME, 0, 0, 0 });
    p = put(p, (const uint8_t[]){ 9, USB_DT_CS_INTERFACE,
            USB_AC_OUTPUT_TERMINAL, ID_OUT,
            USB_AC_OUTPUT_TERMINAL_HEADPHONES & 0xff,
            USB_AC_OUTPUT_TERMINAL_HEADPHONES >> 8, 0, ID_VOLUME, 0 });
    /* the stream: alternate 0 nothing, 1 the sound */
    p = put(p, (const uint8_t[]){ 9, USB_DT_INTERFACE, if_ac + 1, 0, 0,
            USB_CLASS_AUDIO, USB_SUBCLASS_AUDIO_STREAMING, 0, 0 });
    p = put(p, (const uint8_t[]){ 9, USB_DT_INTERFACE, if_ac + 1, 1, 2,
            USB_CLASS_AUDIO, USB_SUBCLASS_AUDIO_STREAMING, 0, 0 });
    p = put(p, (const uint8_t[]){ 7, USB_DT_CS_INTERFACE, USB_AS_GENERAL,
            ID_IN, 1, USB_AS_FORMAT_TYPE_I_PCM, 0 });
    p = put(p, (const uint8_t[]){ 14, USB_DT_CS_INTERFACE,
            USB_AS_FORMAT_TYPE, USB_AS_FORMAT_TYPE_I, 2, 2, 16, RATES,
            rates[0] & 0xff, rates[0] >> 8 & 0xff, rates[0] >> 16,
            rates[1] & 0xff, rates[1] >> 8 & 0xff, rates[1] >> 16 });
    /* this order for the most computers (RockWheel) */
    p = put(p, (const uint8_t[]){ 7, USB_DT_CS_ENDPOINT, USB_AS_EP_GENERAL,
            USB_AS_EP_CS_SAMPLING_FREQ_CTL, 0, 0, 0 });
    p = put(p, (const uint8_t[]){ 9, USB_DT_ENDPOINT, EP_OUT,
            0x05 /* isochronous, asynchronous */, DAC_MPS, 0, interval, 0,
            EP_FB });
    p = put(p, (const uint8_t[]){ 9, USB_DT_ENDPOINT, EP_FB,
            0x11 /* isochronous, feedback */, 4, 0, interval,
            5 /* each 2^5 ms */, 0 });
    return p - dest;
}

static void dac_init(void)
{
    rate = 44100;
    host_vol = 0;
    host_mute = false;
}

static int dac_init_connection(void)
{
    alt = 0;
    return 0;
}

static void dac_disconnect(void)
{
    stream_stop();
    alt = 0;
}

static int dac_set_interface(int interface, int a)
{
    if (interface == if_ac)
        return a == 0 ? 0 : -1;
    if (interface != if_ac + 1 || a < 0 || a > 1)
        return -1;
    alt = a;
    if (a)
        stream_start();
    else
        stream_stop();
    return 0;
}

static int dac_get_interface(int interface)
{
    return interface == if_ac ? 0 : interface == if_ac + 1 ? alt : -1;
}

/* A request's answer (get: its bytes, else 0), or -1 to refuse it */
static int rate_request(struct usb_ctrlrequest *req, uint8_t *d)
{
    if (req->wValue != USB_AS_EP_CS_SAMPLING_FREQ_CTL << 8 ||
        req->wLength != 3)
        return -1;
    if (req->bRequest == USB_AC_SET_CUR)
    {
        uint32_t want = d[0] | d[1] << 8 | (uint32_t)d[2] << 16;
        /* the nearer: a computer may ask for one it was not offered */
        uint32_t r = want > (rates[0] + rates[1]) / 2 ? rates[1] : rates[0];
        if (r != rate)
        {
            bool on = stream != OFF;
            stream_stop();
            rate = r;
            if (on)
                stream_start();
        }
        return 0;
    }
    if (req->bRequest != USB_AC_GET_CUR)
        return -1;
    d[0] = rate;
    d[1] = rate >> 8;
    d[2] = rate >> 16;
    return 3;
}

static int volume_request(struct usb_ctrlrequest *req, uint8_t *d)
{
    int v;

    if (req->wIndex >> 8 != ID_VOLUME || (req->wValue & 0xff) != 0)
        return -1;
    if (req->wValue >> 8 == USB_AC_MUTE_CONTROL && req->wLength == 1)
    {
        if (req->bRequest == USB_AC_SET_CUR)
        {
            host_mute = d[0] != 0;
            set_amplitude();
            return 0;
        }
        d[0] = host_mute;
        return req->bRequest == USB_AC_GET_CUR ? 1 : -1;
    }
    if (req->wValue >> 8 != USB_AC_VOLUME_CONTROL || req->wLength != 2)
        return -1;
    switch (req->bRequest)
    {
    case USB_AC_SET_CUR:
        v = (int16_t)(d[0] | d[1] << 8);
        host_vol = MIN(MAX(v, DAC_VOL_MIN), 0);
        set_amplitude();
        return 0;
    case USB_AC_GET_CUR:
        v = host_vol;
        break;
    case USB_AC_GET_MIN:
        v = DAC_VOL_MIN;
        break;
    case USB_AC_GET_MAX:
        v = 0;
        break;
    case USB_AC_GET_RES:
        v = 256;
        break;
    default:
        return -1;
    }
    d[0] = v;
    d[1] = v >> 8;
    return 2;
}

static bool dac_control_request(struct usb_ctrlrequest *req,
                                uint8_t *reqdata, size_t reqdata_size)
{
    int n = -1;

    (void)reqdata_size;
    if ((req->bRequestType & USB_TYPE_MASK) != USB_TYPE_CLASS)
        return false;
    if ((req->bRequestType & USB_RECIP_MASK) == USB_RECIP_ENDPOINT)
        n = rate_request(req, reqdata);
    else if ((req->wIndex & 0xff) == if_ac)
        n = volume_request(req, reqdata);
    if (n < 0)
        return false;                   /* usb_core stalls it */
    usb_core_control_response(USB_CONTROL_ACK, n ? reqdata : NULL, n);
    return true;
}

struct usb_class_driver usb_cdrv_dac = {
    .needs_exclusive_storage = false,
    .needs_cpu_boost = false,           /* only while it plays */
    .config = 1,
    .ep_allocs_size = ARRAYLEN(ep_allocs),
    .ep_allocs = ep_allocs,
    .set_first_interface = dac_set_first_interface,
    .get_config_descriptor = dac_get_config_descriptor,
    .init_connection = dac_init_connection,
    .init = dac_init,
    .disconnect = dac_disconnect,
    .fast_transfer_complete = dac_fast_complete,
    .control_request = dac_control_request,
    .set_interface = dac_set_interface,
    .get_interface = dac_get_interface,
    .notify_event = dac_notify,
};
