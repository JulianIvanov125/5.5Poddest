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
#ifndef _IPODUI_CFLOW_DRAW_H_
#define _IPODUI_CFLOW_DRAW_H_

/* Cover Flow's pixels. Pure C on np_draw.h (tests/cflow/).
 *
 * A cover is a square of CF_TEX x CF_TEX pixels, stored a column at a
 * time. It is taken back out of the picture Now Playing keeps for every
 * album (np_draw.h: the cover seen aslant), so nothing more is stored on
 * the disk for Cover Flow.
 *
 * The scene is CF_W x CF_H pixels: covers stand on a floor that mirrors
 * them, the one at the front flat, the others turned to face it. The
 * projection and the front-to-back drawing are those of Rockbox's
 * PictureFlow; the smooth picture at rest is RockWheel's idea. */
#include "np_draw.h"

#define CF_TEX      128
#define CF_TEX_PX   (CF_TEX * CF_TEX)
#define CF_W        320
#define CF_H        178
#define CF_FLOOR    142     /* the scene's row under a front cover */
#define CF_ONE      1024    /* one cover, or one pixel, in fixed point */
#define CF_SIDE     4       /* covers drawn on each side of the front */
#define CF_STRIP    8       /* columns drawn at a time */

/* From a composed picture on the ground 'bg' */
void cf_tex_composed(np_px *tex, const np_px *comp);
/* From a plain picture of w x h (row by row), whole, centred on bg */
void cf_tex_plain(np_px *tex, const np_px *src, int w, int h, np_px bg);

struct cf_slide {
    const np_px *tex;
    int x;                  /* its middle, from the scene's, in CF_ONE */
    int z;                  /* how far behind the glass, in CF_ONE */
    int sin, cos;           /* its turn, in CF_ONE */
    int x0, x1;             /* the scene's columns it covers, x1 out */
};
/* The place of the cover 'at' covers (CF_ONE each) right of the front.
 * spin (0..CF_ONE): the front cover turned away by up to a right angle.
 * false: not in the scene. */
bool cf_place(struct cf_slide *s, const np_px *tex, int at, int spin);
/* Columns x0..x1-1 (multiples of CF_STRIP) of the scene, its row 0 at
 * dst. s: the covers from the front to the back; tmp: CF_STRIP * CF_H
 * pixels. smooth: every pixel the mean of what it covers (at rest). */
void cf_draw(np_px *dst, int stride, int x0, int x1, const struct cf_slide *s,
             int n, np_px bg, bool smooth, np_px *tmp);

/* The position after ms on the way to 'to': fast far away, soft at the
 * end, never past it */
int cf_glide(int pos, int to, int ms);

#endif /* _IPODUI_CFLOW_DRAW_H_ */
