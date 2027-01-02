#!/bin/sh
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
# Copyright (C) 2026 the ProkBox5g contributors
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

# Host test of the Listening History (history.c, library.c lib_history())
# and of the smart playlists (library.c lib_smart_count(), _play()).
set -eu
# Host test of an album's copyright line (copyline.c): files made here
set -eu
cd "$(dirname "$0")/../.."
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT
cat > "$TMP/config.h" <<'H'
#include <stdint.h>
#include <stdio.h>
#include <strings.h>
H
cat > "$TMP/file.h" <<'H'
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
static inline off_t filesize(int fd)
{ struct stat s; return fstat(fd, &s) ? 0 : s.st_size; }
H
cat > "$TMP/system.h" <<'H'
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
H
: > "$TMP/string-extra.h"
cat > "$TMP/rbunicode.h" <<'H'
static inline unsigned char *utf8encode(unsigned long c, unsigned char *o)
{
    if (c < 0x80) *o++ = c;
    else if (c < 0x800) { *o++ = 0xc0 | c >> 6; *o++ = 0x80 | (c & 63); }
    else { *o++ = 0xe0 | c >> 12; *o++ = 0x80 | (c >> 6 & 63);
           *o++ = 0x80 | (c & 63); }
    return o;
}
H
cat > "$TMP/t.c" <<'H'
#include <stdio.h>
#include "ipodui/copyline.h"
int main(int c, char **v)
{
    char b[40];
    for (int i = 1; i < c; i++)
        printf("%s\n", copyline_read(v[i], b, sizeof(b)) ? b : "-");
}
H
${HOSTCC:-cc} -std=gnu99 -O1 -g -Wall -Wextra -Werror ${EXTRA_CFLAGS:-} \
    -I"$TMP" -Iapps -o "$TMP/t" "$TMP/t.c" apps/ipodui/copyline.c
python3 - "$TMP" <<'P'
import os, struct, sys
d = sys.argv[1]
def w(n, b): open(os.path.join(d, n), "wb").write(b)
def ss(n): return bytes((n >> s) & 127 for s in (21, 14, 7, 0))
def f3(i, b, v=3):
    return i + (ss(len(b)) if v == 4 else struct.pack(">I", len(b))) + b"\0\0" + b
def id3(v, b): return b"ID3" + bytes((v, 0, 0)) + ss(len(b)) + b + b"\xff\xfb" * 40
t2 = f3(b"TIT2", b"\0" + b"x" * 300)
w("a.mp3", id3(3, t2 + f3(b"TCOP", b"\x01\xff\xfe" + "\u2117 2009 A\u00e9\0".encode("utf-16le"))))
w("b.mp3", id3(4, f3(b"TIT2", b"\3" + b"y" * 200, 4) + f3(b"TCOP", "\3\u00a9 1999  B\nC ".encode(), 4)))
w("c.mp3", id3(2, b"TCR\0\0\x07\x002001 D"[:5] + b"\x07\x002001 D"))
w("d.mp3", id3(3, t2 + b"\0" * 64))
w("e.mp3", id3(3, b"TCOP\x7f\xff\xff\xff\0\0\0broken"))
def at(n, b): return struct.pack(">I", 8 + len(b)) + n + b
data = at(b"data", struct.pack(">II", 1, 0) + "\u2117 2020 Label".encode())
moov = at(b"moov", at(b"mvhd", b"\0" * 100) + at(b"udta", at(b"meta", b"\0" * 4 +
       at(b"hdlr", b"\0" * 25) + at(b"ilst", at(b"\xa9nam", at(b"data", b"\0" * 9)) + at(b"cprt", data)))))
ftyp = at(b"ftyp", b"M4A \0\0\0\0")
w("f.m4a", ftyp + at(b"mdat", b"\0" * 5000) + moov)
w("g.m4a", ftyp + struct.pack(">I", 1) + b"mdat" + b"\0" * 40)
def vc(*c): return struct.pack("<I", 3) + b"enc" + struct.pack("<I", len(c)) + b"".join(
    struct.pack("<I", len(x)) + x for x in c)
def fl(*b): return b"fLaC" + b"".join(bytes((t | (128 if i == len(b) - 1 else 0),)) +
    struct.pack(">I", len(x))[1:] + x for i, (t, x) in enumerate(b))
w("h.flac", fl((0, b"\0" * 34), (4, vc(b"LYRICS=" + b"z" * 900, b"Copyright=" + b"L" * 300))))
w("i.flac", fl((0, b"\0" * 34), (4, vc(b"TITLE=t"))))
w("j.wav", b"RIFF" + b"\0" * 40)
w("k.mp3", b"")
P
cd "$TMP"
./t a.mp3 b.mp3 c.mp3 d.mp3 e.mp3 f.m4a g.m4a h.flac i.flac j.wav k.mp3 none > got
cat > want <<'W'
(P) 2009 Aé
© 1999 B C
2001 D
-
-
(P) 2020 Label
-
LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL
-
-
-
-
W
diff want got && echo "copyline: ok"
