#!/usr/bin/env python3
"""Writes payload/library_needs.h: the functions QSSR's library asks the system for, as the hashed names
in its own import list.
usage: library_needs.py <your decrypted libScePsmlMfsr2b.prx> payload/library_needs.h
SPDX-License-Identifier: GPL-3.0-or-later"""
import struct
import sys

# the letters its import list uses; tests/real/firmware.c shows that each function is found there
LIBRARIES = {"B": "GRAPHICS", "C": "VIDEO", "D": "LIBC", "E": "KERNEL"}

e = open(sys.argv[1], "rb").read()
at, count = struct.unpack_from("<Q", e, 32)[0], struct.unpack_from("<H", e, 56)[0]
parts = [struct.unpack_from("<IIQQQQQQ", e, at + 56 * i) for i in range(count)]


def place(v):
    return next(p[2] + v - p[3] for p in parts if p[0] == 1 and p[3] <= v < p[3] + p[5])


dynamic = next(p for p in parts if p[0] == 2)
tags = {}
for i in range(dynamic[5] // 16):
    tag, value = struct.unpack_from("<QQ", e, dynamic[2] + 16 * i)
    tags.setdefault(tag, value)
names, symbols = place(tags[5]), place(tags[6])
end = min(place(tags[t]) for t in (5, 7, 0x17) if t in tags and place(tags[t]) > symbols)
found = []
for i in range(1, (end - symbols) // 24):
    name, _, _, section, _, _ = struct.unpack_from("<IBBHQQ", e, symbols + 24 * i)
    if name and not section:
        whole = e[names + name : e.index(0, names + name)].decode()
        found.append((whole[:11], LIBRARIES[whole.split("#")[1]]))
with open(sys.argv[2], "w") as f:
    f.write("/* Made by tools/library_needs.py: what QSSR's library asks the system for.\n * SPDX-License-Identifier: GPL-3.0-or-later */\n")
    f.write("static const struct {\n  char name[12];\n  int library;\n} qssr_needs[] = {\n")
    for i in range(0, len(found), 3):
        f.write("    " + " ".join('{"%s", %s},' % n for n in found[i : i + 3]) + "\n")
    f.write("};\n")
