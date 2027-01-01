#!/usr/bin/env python3
#***************************************************************************
#               __________                   __    __________
#    Open       \______   \_______    ____  |  | __\______   \  ____  ___  ___
#    Source      |     ___/\_  __ \  /  _ \ |  |/ / |    |  _/ /  _ \ \  \/  /
#    Player      |    |     |  | \/ (  <_> )|    <  |    |   \(  <_> ) >    <
#    Firmware    |____|     |__|     \____/ |__|_ \ |______  / \____/ /__/\_ \
#                                                \/        \/               \/
#
# Custom firmware for the iPod Video, 5th generation (5G and 5.5G).
# Not affiliated with or endorsed by Apple Inc.
#
# Copyright (C) 2026 prokopto-dev
#
# This program is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation; either version 2
# of the License, or (at your option) any later version.
#
# This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
# KIND, either express or implied.
#
#***************************************************************************


"""make_photos.py DISK: synced photos made up for the simulator, as a
computer leaves them: /Photos/Photo Database and /Photos/Thumbs/F*.ithmb,
45 landscapes in three albums. Nobody's pictures."""
import math, os, struct, sys

N = 45


def paint(i, w, h):
    """A sky, a sun and hills; each third one upright, with bars"""
    import colorsys
    out = bytearray()
    hue = i * 0.37 % 1
    sky = colorsys.hsv_to_rgb(hue, .55, .95)
    low = colorsys.hsv_to_rgb((hue + .12) % 1, .35, 1)
    hill = colorsys.hsv_to_rgb((hue + .45) % 1, .6, .55)
    sx, sy, upright = .2 + .6 * (i * 7 % 10) / 10, .3, i % 3 == 2
    for y in range(h):
        v = y / h
        for x in range(w):
            u = x / w
            if upright and abs(u - .5) > .28 and w > 100:
                c = (0, 0, 0)
            else:
                a = .62 + .09 * math.sin(u * 6 + i)
                b = .78 + .07 * math.sin(u * 9 + 2 * i)
                if v > b:
                    c = [k * .6 for k in hill]
                elif v > a:
                    c = hill
                elif (u - sx) ** 2 * 1.78 + (v - sy) ** 2 < .008:
                    c = (1, 1, .9)
                else:
                    c = [p + (q - p) * v / .7 for p, q in zip(sky, low)]
            r, g, bl = (min(255, int(k * 255)) for k in c)
            out += struct.pack("<H", r >> 3 << 11 | g >> 2 << 5 | bl >> 3)
    return bytes(out)


def rec(tag, head, size, body=b"", count=None):
    h = tag + struct.pack("<II", size, size + len(body)
                          if count is None else count) + head
    return h.ljust(size, b"\0") + body


def text(kind, s):
    b = s.encode("utf-16-le")
    return rec(b"mhod", struct.pack("<H", kind), 24,
               struct.pack("<IB7x", len(b), 2) + b + b"\0" * (-len(b) % 4))


def picture(fmt, off, size, w, h):
    ni = rec(b"mhni", struct.pack("<IIIIhhhh", 1, fmt, off, size, 0, 0, h, w),
             76, text(3, ":Thumbs:F%d_1.ithmb" % fmt))
    return rec(b"mhod", struct.pack("<H", 2), 24, ni)


def album(name, kind, ids):
    return rec(b"mhba", struct.pack("<IIIIHB", 1, len(ids), 500, 0, 0, kind), 148,
               text(1, name) + b"".join(
                   rec(b"mhia", struct.pack("<II", 0, i), 40) for i in ids))


def main(disk):
    thumbs = os.path.join(disk, "Photos", "Thumbs")
    os.makedirs(thumbs, exist_ok=True)
    items = b""
    with open(os.path.join(thumbs, "F1036_1.ithmb"), "wb") as small, \
            open(os.path.join(thumbs, "F1024_1.ithmb"), "wb") as full:
        for i in range(N):
            small.write(paint(i, 50, 41))
            full.write(paint(i, 320, 240))
            items += rec(b"mhii", struct.pack("<III", 2, 100 + i, 0), 152,
                         picture(1024, i * 153600, 153600, 320, 240)
                         + picture(1036, i * 4100, 4100, 50, 41))
    ids = [100 + i for i in range(N)]
    lists = [album("Library", 1, ids[::-1]),
             album("\u0412\u0456\u0434\u043f\u0443\u0441\u0442\u043a"
                   "\u0430 2026", 2, ids[:12]),
             album("Hills", 2, ids[::5])]
    db = rec(b"mhsd", struct.pack("<H", 1), 96,
             rec(b"mhli", b"", 92, count=N) + items)
    db += rec(b"mhsd", struct.pack("<H", 2), 96,
              rec(b"mhla", b"", 92, count=len(lists)) + b"".join(lists))
    with open(os.path.join(disk, "Photos", "Photo Database"), "wb") as f:
        f.write(rec(b"mhfd", struct.pack("<III", 0, 2, 2), 132, db))


main(sys.argv[1])
