#!/usr/bin/env python3
"""A year of Listening History from iTunes' play counts, for the time before
the firmware kept its own (apps/ipodui/history.h).

    python3 scripts/history_from_itunes.py MOUNT YEAR [OUT.dat]

iTunesDB has how often each song was played and when it was played last, not
when each play was. So only songs whose last play was in YEAR, and that came
into the library in YEAR, are taken: all their plays were in it. The last play
has its time; the others are marked HISTORY_UNTIMED. Reads iTunesDB, writes
one new file, never over an existing one."""
import os
import struct
import sys

MAC_EPOCH = 2082844800          # 1904 to 1970; both clocks are local time
HEAD = b"PBHP\1".ljust(16, b"\0")


def mix(h, s):
    for c in s.encode()[:100]:
        h = ((h ^ c) * 0x100000001B3) & (2**64 - 1)
    return ((h ^ 0xFF) * 0x100000001B3) & (2**64 - 1)


def key(title, artist, album):  # history_key()
    return mix(mix(mix(0xCBF29CE484222325, title), artist), album) or 1


def songs(db):
    at = db.index(b"mhlt")
    head, n = struct.unpack_from("<II", db, at + 4)
    at += head
    for _ in range(n):
        if db[at:at + 4] != b"mhit":
            sys.exit("iTunesDB: no song where one should be")

        def u(off):
            return struct.unpack_from("<I", db, at + off)[0]
        text = {}
        m = at + u(4)
        for _ in range(u(12)):
            total, kind = struct.unpack_from("<II", db, m + 8)
            if kind in (1, 3, 4):       # title, album, artist
                enc, size = struct.unpack_from("<II", db, m + 24)
                text[kind] = db[m + 40:m + 40 + size].decode(
                    "utf-8" if enc == 2 else "utf-16-le", "replace")
            m += total
        if u(0xD0) in (0, 1):           # music
            yield (u(0x50), u(0x58) - MAC_EPOCH, u(0x68) - MAC_EPOCH,
                   u(0x28) // 1000,
                   key(text.get(1, ""), text.get(4, ""), text.get(3, "")))
        at += u(8)


def start(year):
    days = 365 * (year - 1970) + (year - 1969) // 4
    return days * 86400


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    mount, year = sys.argv[1], int(sys.argv[2])
    out = sys.argv[3] if len(sys.argv) == 4 else os.path.join(
        mount, ".rockbox", "history", "%d.dat" % year)
    with open(os.path.join(mount, "iPod_Control/iTunes/iTunesDB"), "rb") as f:
        db = f.read()
    recs, left = [], 0
    for plays, last, added, secs, k in songs(db):
        if not plays or not start(year) <= last < start(year + 1):
            continue
        if added < start(year):
            left += 1                   # older plays may be among them
            plays = 1
        for i in range(plays):
            recs.append((last, k & 0xFFFFFFFF, k >> 32, min(secs, 0xFFFF),
                         int(i < plays - 1)))
    recs.sort()
    if not recs:
        sys.exit("no plays in %d" % year)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "xb") as f:
        f.write(HEAD + b"".join(struct.pack("<IIIHH", *r) for r in recs))
    print("%d: %d plays of %d songs, %.1f hours%s" % (
        year, len(recs), sum(not r[4] for r in recs),
        sum(r[3] for r in recs) / 3600,
        "; %d songs are older, one play each" % left if left else ""))


if __name__ == "__main__":
    main()
