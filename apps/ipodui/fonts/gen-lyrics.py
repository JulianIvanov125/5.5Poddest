#!/usr/bin/env python3
"""The large font of the lyrics that follow the song, cut out of RockWheel's
37-Inter-Bold-Lyrics.fnt (Inter Bold, SIL OFL 1.1, OFL-INTER.txt): the shell
fonts' characters only (U+0020..U+0491 and the slots of
firmware/include/font_shell_map.h), in cells as narrow as they allow, so the
glyph cache stays small.

  gen-lyrics.py <37-Inter-Bold-Lyrics.fnt> [out.fnt]
"""
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FIRST, LAST = 0x20, 0x491


def slots():
    text = open(os.path.join(HERE, '../../../firmware/include/font_shell_map.h'),
                encoding='utf-8').read()
    body = text.split('font_shell_slot[32] = {')[1].split('};')[0]
    body = re.sub(r'/\*.*?\*/', '', body)
    return [int(v, 16) for v in re.findall(r'0x[0-9A-Fa-f]+|\b0\b', body)]


def main():
    data = open(sys.argv[1], 'rb').read()
    out = sys.argv[2] if len(sys.argv) > 2 else \
        os.path.join(HERE, '37-ShellLyrics-Bold.fnt')
    _, h, asc, depth = struct.unpack_from('<4H', data, 4)
    first, default, size, nbits, noff, nwid = struct.unpack_from(
        '<6I', data, 12)
    if data[:4] != b'RB12' or depth != 1:
        sys.exit('gen-lyrics: not a 4-bit RB12 font')
    wide = nbits >= 0xFFDB
    pos = 36 + nbits
    pos = (pos + 3) & ~3 if wide else (pos + 1) & ~1
    offs = struct.unpack_from('<%d%s' % (noff, 'I' if wide else 'H'), data, pos)
    wids = data[pos + noff * (4 if wide else 2):][:nwid]
    slot = slots()
    assert len(slot) == 32

    def glyph(c):
        if not first <= c < first + size:
            c = default
        w = wids[c - first]
        at = 36 + offs[c - first]
        return w, data[at:at + (w * h + 1) // 2]

    bits, seen, new, widths = bytearray(), {}, [], bytearray()
    for c in range(FIRST, LAST + 1):
        src = slot[c - 0x80] if 0x80 <= c <= 0x9F else c
        # no glyphs of the shell's between the Latin and the Cyrillic part
        g = glyph(default if 0x24F < src < 0x401 and c > 0x9F else src)
        if g not in seen:
            seen[g] = len(bits)
            bits += g[1]
        new.append(seen[g])
        widths.append(g[0])
    wide = len(bits) >= 0xFFDB
    body = bytes(bits)
    body += b'\0' * (-(36 + len(body)) % (4 if wide else 2))
    body += struct.pack('<%d%s' % (len(new), 'I' if wide else 'H'), *new)
    head = data[:4] + struct.pack('<4H6I', max(widths), h, asc, depth, FIRST,
                                  default, len(new), len(bits), len(new),
                                  len(new))
    open(out, 'wb').write(head + body + bytes(widths))
    print('%s: %d B, %d glyphs, cells up to %d x %d'
          % (os.path.basename(out), len(head + body) + len(widths), len(seen),
             max(widths), h))


if __name__ == '__main__':
    main()
