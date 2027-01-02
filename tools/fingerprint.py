#!/usr/bin/env python3
"""A fingerprint of code that two games on one engine share, so a same-engine game can be
recognised from its program alone.

The engine's plug-in start-up and its interface are byte-identical across the engine's games; only
the bytes that linking changes differ. A fingerprint is a short, distinctive run of that code with
those bytes left out. Make one from a game we know, then look for it in another game's program:
where it fits is the plug-in there, and the game's own calls to it can be followed from that point.

This held once: a fingerprint of Pragmata's plug-in start-up is found, byte for byte, in Resident
Evil Requiem's program.

usage: fingerprint.py <eboot> <at> [<at>...]                print a fingerprint at each address
       fingerprint.py --find <known> <new> <at> [<at>...]   look for each address's fingerprint in <new>
SPDX-License-Identifier: GPL-3.0-or-later"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from marks import along, load, places


def run_at(program, at):
    mem, end = load(program)
    code = bytes(mem[:end])
    runs = along(code, at, False)
    if not runs:
        print("%x: nothing distinctive here" % at)
        return None
    return runs[0]


def fingerprint(program, at):
    r = run_at(program, at)
    if r:
        m, start = r
        key, key_at, n, mask, h = m
        print("0x%x: key=%08x key_at=%d len=%d mask=0x%x hash=0x%x"
              % (start, struct.unpack("<I", key)[0], key_at, n, mask, h))


def find(known, new, at):
    r = run_at(known, at)
    if not r:
        return
    m, start = r
    mem, end = load(new)
    code = bytes(mem[:end])
    hits = places(code, m)
    print("%x (known 0x%x): found %d time%s%s"
          % (at, start, len(hits), "" if len(hits) == 1 else "s",
             " at " + ", ".join("0x%x" % x for x in hits) if hits else ""))


def main():
    if len(sys.argv) >= 5 and sys.argv[1] == "--find":
        known, new = sys.argv[2], sys.argv[3]
        for a in sys.argv[4:]:
            find(known, new, int(a, 0))
        return
    for a in sys.argv[2:]:
        fingerprint(sys.argv[1], int(a, 0))


if __name__ == "__main__":
    main()
