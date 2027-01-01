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
"""Makes podcasts.itdb: an iTunesDB with two podcast episodes of one show and
a song, as iTunes writes them (media type 5: audio and podcast; the files
themselves say nothing).  python3 -I make_podcasts.py > podcasts.itdb"""
import struct
import sys


def text(kind, s):
    b = s.encode("utf-16le")
    return struct.pack("<4s9I", b"mhod", 24, 40 + len(b), kind, 0, 0, 1,
                       len(b), 1, 0) + b


def song(no, kind, name, show, by, path):
    t = text(1, name) + text(3, show) + text(4, by) + text(2, path)
    h = bytearray(0x184)
    struct.pack_into("<4s4I", h, 0, b"mhit", len(h), len(h) + len(t), 4, no)
    struct.pack_into("<I", h, 0xd0, kind)
    return bytes(h) + t


def part(kind, tag, items):
    b = struct.pack("<4sII", tag, 92, len(items)).ljust(92, b"\0")
    b += b"".join(items)
    return struct.pack("<4sIII", b"mhsd", 96, 96 + len(b),
                       kind).ljust(96, b"\0") + b


M = ":iPod_Control:Music:F00:"
body = part(1, b"mhlt", [
    song(1, 5, "First Episode", "Fixture Show", "Fixture Host", M + "PODA.mp3"),
    song(2, 5, "Second Episode", "Fixture Show", "Fixture Host",
         M + "PODB.mp3"),
    song(3, 1, "Synced Song", "Fixture Album", "Fixture Singer",
         M + "SONG.mp3")]) + part(2, b"mhlp", [])
sys.stdout.buffer.write(struct.pack("<4sII", b"mhbd", 244, 244 + len(body))
                        .ljust(244, b"\0") + body)
