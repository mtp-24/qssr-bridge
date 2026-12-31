#!/usr/bin/env python3
"""Lists what a new game's build header needs from its program: the number of imports, the import
slots of the functions that matter here, and room for the starter.
usage: imports.py <your decrypted eboot.elf>     (nothing of it is copied anywhere)
SPDX-License-Identifier: GPL-3.0-or-later"""
import struct, sys
from pathlib import Path

KNOWN = {"YndgXqQVV7c": "scePadReadState (the controller hook)",
         "tU5e3f9gSiU": "sceKernelIsTrinityMode (\"is this a Pro?\")",
         "g8cM39EUZ6o": "sceSysmoduleLoadModule"}
LOAD, DYNAMIC, PAGE, SPARE = 1, 2, 0x4000, 0x200
PLTRELSZ, STRTAB, SYMTAB, STRSZ, JMPREL, LIBRARY = 2, 5, 6, 10, 0x17, 0x61000049
DIGITS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-"  # library numbers


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    elf = Path(sys.argv[1]).read_bytes()
    if elf[:4] != b"\x7fELF":
        sys.exit("not a decrypted program: it must start with 7f 45 4c 46")
    table, = struct.unpack_from("<Q", elf, 0x20)
    count, = struct.unpack_from("<H", elf, 0x38)
    # type, flags, place in the file, address, (physical), size in the file, size in memory
    parts = [struct.unpack_from("<IIQQQQQ", elf, table + 56 * i) for i in range(count)]

    def at(address):
        for kind, _, offset, start, _, size, _ in parts:
            if kind == LOAD and start <= address < start + size:
                return offset + address - start
        sys.exit(f"0x{address:x} is not in the file")

    where, size = next((p[2], p[5]) for p in parts if p[0] == DYNAMIC)
    entries = [struct.unpack_from("<QQ", elf, where + i) for i in range(0, size, 16)]
    tags = dict(entries)
    names = elf[at(tags[STRTAB]):][:tags[STRSZ]]

    def text(offset):
        return names[offset:names.index(b"\0", offset)].decode()

    libraries = {v >> 48: text(v & 0xffffffff) for tag, v in entries if tag == LIBRARY}
    symbols, slots = at(tags[SYMTAB]), at(tags[JMPREL])
    n = tags[PLTRELSZ] // 24
    print(f"imports: {n}")
    for i in range(n):
        slot, info = struct.unpack_from("<QQ", elf, slots + 24 * i)
        name, = struct.unpack_from("<I", elf, symbols + 24 * (info >> 32))
        function, library, *_ = text(name).split("#") + [""]
        number = 0
        for c in library:
            number = number * 64 + DIGITS.index(c)
        library = libraries.get(number, "?")
        print(f"0x{slot:x}  {function}  {library:24}  {KNOWN.get(function, '')}".rstrip())
    end = max(p[3] + p[6] for p in parts if p[0] == LOAD and p[1] & 2)
    room = -end % PAGE
    first = (end + 15) & ~15
    print(f"the writable part ends at 0x{end:x}, its page at 0x{end + room:x}: " +
          (f"the starter fits from 0x{first:x} on" if end + room - first >= SPARE else
           "too little room for the starter, look for another place"))


main()
