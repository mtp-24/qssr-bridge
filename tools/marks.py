#!/usr/bin/env python3
"""Makes a game's "marks": what lets the payload find this version's addresses in another version.

usage: marks.py <readable program> <build_X.h> <PREFIX> <out.h>    make them
       marks.py --check <readable program> <build_X.h> <PREFIX> <marks.h>   look for them

A mark is a short stretch of code near a use of an address. Kept of it: its length, which bytes
count (not those that change whenever the program is linked anew), four bytes to look for, and a
hash of the rest. None of the game's code can be read back from that. A build header says which
addresses are wanted in lines like
    #define GTA6_EXECUTE 0x62eae60u
Those ending in _VERSION, _IMPORTS or _SPARE, and import slots, are found in other ways.

Needs LLVM's llvm-objdump and llvm-objcopy (LLVM=folder). SPDX-License-Identifier: GPL-3.0-or-later"""
import os, re, struct, subprocess, sys, tempfile
from collections import defaultdict

LLVM = os.environ.get("LLVM", "/opt/homebrew/opt/llvm/bin/")
MOST = 6          # marks for each address
LONGEST = 64      # bytes in a mark
SHORTEST = 24     # bytes that count


def load(path):
    """The program as it lies in memory, and where its code ends."""
    d = open(path, "rb").read()
    e = d[d.find(b"\x7fELF"):]
    ph, n = struct.unpack_from("<Q", e, 32)[0], struct.unpack_from("<H", e, 56)[0]
    seg = [struct.unpack_from("<IIQQQQQQ", e, ph + 56 * i) for i in range(n)]
    kinds = (1, 0x61000010)
    mem = bytearray(max(s[3] + s[6] for s in seg if s[0] in kinds))
    if d[:4] == b"\x7fELF":
        for s in seg:
            if s[0] in kinds:
                mem[s[3]:s[3] + s[5]] = d[s[2]:s[2] + s[5]]
    else:
        for k in range(struct.unpack_from("<H", d, 0x18)[0]):
            pr, off, fs, _ = struct.unpack_from("<4Q", d, 0x20 + 32 * k)
            i = (pr >> 20) & 0xFFF
            if pr & 0x800 and i < n and seg[i][0] in kinds:
                mem[seg[i][3]:seg[i][3] + fs] = d[off:off + fs]
    code = max(s[3] + s[5] for s in seg if s[0] == 1 and s[1] & 1)
    return mem, code


def wanted(header, prefix, end=1 << 32):
    text = open(header).read().replace("\\\n", " ")
    out = {}
    for name, value in re.findall(r"#define %s_(\w+)\s+(0x[0-9a-f]+)u\b" % prefix, text):
        if not re.search(r"(^SPARE$|^SLOT_|_VT_)", name) and 0x1000 <= int(value, 16) < end:
            out[name] = int(value, 16)
    for name, body in re.findall(r"#define %s_(\w+_AT)\s+\{([^}]*)\}" % prefix, text):
        for i, v in enumerate(re.findall(r"0x[0-9a-f]+", body)):
            out["%s_%d" % (name, i)] = int(v, 16)
    return out


def uses(code, targets):
    """{address: [(place of the 4-byte number, bytes after it)]}: calls, jumps, and data"""
    want, out = set(targets), defaultdict(list)
    for m in re.finditer(rb"(?=[\xe8\xe9\x05\x0d\x15\x1d\x25\x2d\x35\x3d]...[\x00-\x0f\xf0-\xff])",
                         code, re.S):
        p = m.start() + 1
        t = p + 4 + int.from_bytes(code[p:p + 4], "little", signed=True)
        for after in (0,) if code[p - 1] >= 0xE8 else (0, 1, 2, 4):
            if t + after in want:
                out[t + after].append((p, after))
    return out


def instructions(code, a, b):
    """[(start, end, [offsets of bytes that linking changes])]"""
    with tempfile.TemporaryDirectory() as d:
        raw = os.path.join(d, "c")
        open(raw, "wb").write(code[a:b])
        subprocess.check_call([LLVM + "llvm-objcopy", "-I", "binary", "-O", "elf64-x86-64",
                               "--rename-section", ".data=.text,code", raw, raw + ".o"])
        text = subprocess.run([LLVM + "llvm-objdump", "-d", "-M", "intel", raw + ".o"],
                              capture_output=True, text=True, check=True).stdout
    out = []
    for l in text.splitlines():
        m = re.match(r"\s*([0-9a-f]+): ((?:[0-9a-f]{2}[ \t])+)\s*(.*)", l)
        if not m:
            continue
        at, b_, what = int(m[1], 16), bytes.fromhex(m[2]), m[3]
        end, moving = at + len(b_), []
        q = re.search(r"\[rip ([+-]) 0x([0-9a-f]+)\]|\[rip\]", what)
        if q:
            v = int(q[2], 16) * (1 if q[1] == "+" else -1) if q[2] else 0
            i = b_.find(struct.pack("<i", v), 1)
            moving = list(range(i, i + 4))
        elif re.match(r"(call|j\w+)\s+0x", what):
            moving = list(range(len(b_) - (1 if len(b_) == 2 else 4), len(b_)))
        out.append((a + at, a + end, [a + at + i for i in moving]))
    return out


def fnv(data):
    h = 0xCBF29CE484222325
    for b in data:
        h = (h ^ b) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
    return h


def places(code, m):
    """where a mark (key, key's place, length, mask, hash) fits"""
    key, at, n, mask, h = m
    out, p = [], code.find(key)
    while p >= 0:
        s = p - at
        if s >= 0 and s + n <= len(code) and \
                fnv(code[s + i] for i in range(n) if mask >> i & 1) == h:
            out.append(s)
        p = code.find(key, p + 1)
    return out


def mark(code, part):
    """part: instructions in a row. (key, its place, length, mask, hash), or None"""
    a, b = part[0][0], part[-1][1]
    moving = {o for x in part for o in x[2]}
    mask = sum(1 << o - a for o in range(a, b) if o not in moving)
    keys = [o for o in range(a, b - 3) if not moving & set(range(o, o + 4))]
    if bin(mask).count("1") < SHORTEST or not keys:
        return None
    keys = keys[::len(keys) // 12 + 1]
    rare = min(keys, key=lambda o: code.count(bytes(code[o:o + 4]), 0, 0x400000))
    return (bytes(code[rare:rare + 4]), rare - a, b - a, mask,
            fnv(code[o] for o in range(a, b) if o not in moving))


def fits_here(code, part):
    """The mark of these instructions, if they are found nowhere else"""
    m = mark(code, part) if part else None
    return m if m and places(code, m) == [part[0][0]] else None


def around_number(code, place, after):
    """One mark with the 4 bytes at `place` in it: (mark, start). None also if the instruction does
    not end `after` bytes behind them: then they lead to a neighbour of what is wanted."""
    listing = instructions(code, max(0, place - 0x90), min(len(code), place + 0x90))
    here = next((i for i, x in enumerate(listing) if x[0] <= place < x[1]), None)
    if here is None or place not in listing[here][2] or listing[here][1] - place - 4 != after:
        return None
    for left in (4, 8, 1, 0, 12):
        i = j = max(0, here - left)
        while j < len(listing) and listing[j][1] - listing[i][0] <= LONGEST:
            j += 1
        m = fits_here(code, listing[i:j]) if j > here else None
        if m:
            return m, listing[i][0]
    return None


def along(code, place, starts_here):
    """Marks one behind the other near a place in the code, none over another. starts_here: a
    function begins there, so nothing before it counts."""
    a = place if starts_here else max(0, place - 0x100)
    listing = instructions(code, a, min(len(code), place + 0x180))
    if not starts_here:
        listing = [x for x in listing if x[0] >= a + 0x20]  # it takes a while to fall into step
    out, part = [], []
    for x in listing + [None]:
        if x is None or x[1] - (part[0][0] if part else x[0]) > LONGEST:
            m = fits_here(code, part)
            if m:
                out.append((m, part[0][0]))
            part = []
        is_end = x and x[0] > place and code[x[0]:x[0] + 3] == b"\xcc\xcc\xcc"
        if x is None or is_end and out:
            break  # a very short function: what comes after it helps to tell it
        part.append(x)
    return sorted(out, key=lambda g: abs(g[1] - place))


def make(program, header, prefix, out):
    mem, end = load(program)
    code = bytes(mem[:end])
    names = wanted(header, prefix, len(mem))
    used = uses(code, names.values())
    rows, poor = [], []
    for index, (name, target) in enumerate(names.items()):
        got = []  # (mark, start, place of the address or number, what follows it)

        def take(m, start, place, after):
            if all(start + m[2] <= g[1] or g[1] + g[0][2] <= start for g in got):
                got.append((m, start, place, after))

        if target < end:
            for m, start in along(code, target, "_AT_" not in name)[:3]:
                take(m, start, target, None)
        sites = used.get(target, [])
        # spread over the program: one part of it may be written anew while others stay
        step = max(1, len(sites) // 24)
        for place, after in [x for i in range(step) for x in sites[i::step]][:96]:
            if len(got) >= MOST:
                break
            near = around_number(code, place, after)
            if near:
                take(*near, place, after)
        if len(got) < 2:
            poor.append("%s: %d" % (name, len(got)))
        rows += [(index, *g) for g in got]
    with open(out, "w") as f:
        p = prefix.lower()
        f.write("/* Made by tools/marks.py from %s: what to look for in other versions.\n"
                " * Do not edit. SPDX-License-Identifier: GPL-3.0-or-later */\n#pragma once\n"
                '#include "../../payload/search.h"\n\n' % os.path.basename(header))
        f.write("static const char *const %s_names[] = {\n" % p)
        f.writelines('    "%s",\n' % n for n in names)
        f.write("};\nstatic const uint32_t %s_known[] = {\n" % p)
        f.writelines("    0x%x,\n" % v for v in names.values())
        f.write("};\n/* see qb_mark */\nstatic const qb_mark %s_marks[] = {\n" % p)
        for i, (key, at, n, mask, h), start, place, after in rows:
            f.write("    {%d, 0x%08x, %d, %d, %d, %d, 0x%x, 0x%x},\n" % (
                i, struct.unpack("<I", key)[0], at, n, place - start, -1 if after is None else after,
                mask, h))
        f.write("};\n_Static_assert(%d <= QB_MAX_PLACES && %d <= QB_MAX_MARKS, \"too many\");\n"
                % (len(names), len(rows)))
        f.write("static const qb_marks %s_to_find = {%s_names, %s_known, %d, %s_marks, %d};\n"
                % (p, p, p, len(names), p, len(rows)))
    print("%d addresses, %d marks%s" % (len(names), len(rows),
                                        "; fewer than two for " + ", ".join(poor) if poor else ""))


def read_marks(path):
    text = open(path).read()
    names = re.findall(r'^    "(\w+)",$', text, re.M)
    rows = [[int(x, 0) for x in l.split(", ")] for l in re.findall(r"^    \{(.*)\},$", text, re.M)]
    return names, rows


def find(code, rows):
    """{index: {address: [marks that say so, and how many of them are not at a distance]}}"""
    out = defaultdict(lambda: defaultdict(lambda: [0, 0]))
    for i, key, at, n, off, after, mask, h in rows:
        p = places(code, (struct.pack("<I", key), at, n, mask, h))
        if len(p) != 1:
            continue
        a = p[0] + off
        if after >= 0:
            a += 4 + after + int.from_bytes(code[a:a + 4], "little", signed=True)
        out[i][a][0] += 1
        out[i][a][1] += after >= 0 or 0 <= off < n
    return out


def check(program, header, prefix, marks):
    mem, end = load(program)
    names, rows = read_marks(marks)
    truth, found = wanted(header, prefix, len(mem)), find(bytes(mem[:end]), rows)
    count = defaultdict(int)
    for i, key, at, n, off, after, mask, h in rows:  # does each number lead where it is said to?
        p = places(bytes(mem[:end]), (struct.pack("<I", key), at, n, mask, h))
        if after >= 0 and len(p) == 1 and not around_number(bytes(mem[:end]), p[0] + off, after):
            count["WRONG, sure"] += 1
            print("%s: a mark leads to a neighbour" % names[i])
    for i, name in enumerate(names):
        f = found.get(i, {})
        best = max(f, key=lambda a: f[a][0]) if f else None
        is_sure = len(f) == 1 and f[best][0] >= 2 and f[best][1] > 0
        verdict = "none" if not f else "?" if name not in truth else \
            ("right" if truth[name] == best else "WRONG") + (", sure" if is_sure else "")
        count[verdict] += 1
        print("%-20s %-12s %s" % (name, verdict,
                                  ", ".join("0x%x by %d (%d)" % (a, *v) for a, v in f.items())))
    print(", ".join("%d %s" % (n, v) for v, n in sorted(count.items())))
    return count["WRONG, sure"]


if __name__ == "__main__":
    if len(sys.argv) == 6 and sys.argv[1] == "--check":
        sys.exit(1 if check(*sys.argv[2:]) else 0)
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    make(*sys.argv[1:])
