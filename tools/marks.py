#!/usr/bin/env python3
"""Makes a game's "marks": what lets the payload find this version's addresses in another version.

usage: marks.py <readable program> <build_X.h> <PREFIX> <out.h>    make them
       marks.py --check <readable program> <build_X.h> <PREFIX> <marks.h>   look for them
       marks.py --combine <out.h> <base.h> <other.h> [more.h...]   merge several versions

A mark is a short stretch of code near a use of an address. Kept of it: its length, which bytes
count (not those that change whenever the program is linked anew), four bytes to look for, and a
hash of the rest. None of the game's code can be read back from that. A build header says which
addresses are wanted in lines like
    #define GTA6_EXECUTE 0x62eae60u
Those ending in _VERSION, _IMPORTS or _SPARE, and import slots, are found in other ways.

Needs LLVM's llvm-objdump and llvm-objcopy (LLVM=folder). SPDX-License-Identifier: GPL-3.0-or-later"""
import os, re, struct, subprocess, sys, tempfile
from collections import Counter, defaultdict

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
    checks = re.search(r"^#define %s_CHECKS[ \t]+(.+)$" % prefix, text, re.M)
    if checks:
        defines = dict(re.findall(r"^#define (\w+)[ \t]+(0x[0-9a-f]+)u?\b", text, re.M))
        for i, expr in enumerate(re.findall(r"\{\s*([^{}]+?),\s*\{", checks[1])):
            match = re.fullmatch(r"(\w+)(?:\s*([+-])\s*(0x[0-9a-f]+|\d+))?", expr)
            if not match:
                continue
            word, sign, delta = match.groups()
            value = int(defines.get(word, word).rstrip("u"), 16) if word in defines or word.startswith("0x") else 0
            if delta:
                value += int(delta, 0) * (-1 if sign == "-" else 1)
            if 0x1000 <= value < end:
                out["CHECK_%d" % i] = value
    return out


def name_strings(header, prefix):
    """{name: the console-variable text} for places whose build line names one (`/* r.... */`)."""
    text = open(header).read().replace("\\\n", " ")
    return dict(re.findall(r"#define %s_(\w+)\s+0x[0-9a-f]+u\s*/\*\s*(r\.[A-Za-z0-9_.-]+)" % prefix, text))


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


def references_to(code, address):
    """The same shape as one entry of uses(): the places (and bytes after) that reach `address`."""
    out = []
    for m in re.finditer(rb"(?=[\xe8\xe9\x05\x0d\x15\x1d\x25\x2d\x35\x3d]...[\x00-\x0f\xf0-\xff])",
                         code, re.S):
        p = m.start() + 1
        t = p + 4 + int.from_bytes(code[p:p + 4], "little", signed=True)
        for after in (0,) if code[p - 1] >= 0xE8 else (0, 1, 2, 4):
            if t + after == address:
                out.append((p, after))
    return out


def bases(code):
    """{address: how many places reach it}, every RIP-relative target. For a wanted address that no
    code reaches directly: it may sit a fixed offset past a base that code does reach."""
    out = Counter()
    for m in re.finditer(rb"(?=[\xe8\xe9\x05\x0d\x15\x1d\x25\x2d\x35\x3d]...[\x00-\x0f\xf0-\xff])",
                         code, re.S):
        p = m.start() + 1
        t = p + 4 + int.from_bytes(code[p:p + 4], "little", signed=True)
        out[t] += 1
    return out


def _findall(code, needle):
    return [m.start() for m in re.finditer(re.escape(needle), code)]


def _rip(code, p):
    """the target of the RIP-relative 4-byte number whose bytes begin at `p`"""
    return p + 4 + int.from_bytes(code[p:p + 4], "little", signed=True)


def string_targets(code, mem, b):
    """The stores following references to the setting name, using the same window as search.c."""
    found = set()
    for m in _findall(code, b"\x48\x8d\x35"):  # lea rsi, [rip+disp]
        if m + 7 > len(code):
            continue
        at = _rip(code, m + 3)
        if at < 0 or mem[at:at + len(b)] != b:
            continue
        end = min(len(code), m + 7 + 0x47)
        mov = code.find(b"\x48\x89\x05", m + 7, end)
        if mov >= 0 and mov + 7 <= end:
            found.add(_rip(code, mov + 3))
    return found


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
    reached = bases(code)
    rows, poor = [], []
    for index, (name, target) in enumerate(names.items()):
        got = []  # (mark, start, place of the address or number, what follows it, fixed offset)

        def take(m, start, place, after, extra=0):
            if all(start + m[2] <= g[1] or g[1] + g[0][2] <= start for g in got):
                got.append((m, start, place, after, extra))

        if target < end:
            if name in {"ASKS_PRO", "ASKS_MODULE"} and code[target - 5] == 0xe8:
                near = around_number(code, target - 4, 0)
                if near and near[1] <= target < near[1] + near[0][2]:
                    take(*near, target, None)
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
        if len(got) < 2:  # no code reaches it: a fixed offset past a base that is reached
            for d in range(1, 0x40):
                if reached[target - d] < 2:
                    continue
                for place, after in references_to(code, target - d)[:MOST]:
                    near = around_number(code, place, after)
                    if near:
                        take(*near, place, after, d)
                break
        if len(got) < 2:
            poor.append("%s: %d" % (name, len(got)))
        rows += [(index, *g) for g in got]
    anchors = []
    for name, s in name_strings(header, prefix).items():
        if name not in names:
            continue
        b = s.encode("utf-16-le") + b"\x00\x00"  # null-terminated: not a longer string's start
        if len(b) > 128:  # find_strings keeps the text in a 128-byte buffer
            continue
        if string_targets(code, mem, b) == {names[name]}:
            anchors.append((list(names).index(name), b))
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
        for i, (key, at, n, mask, h), start, place, after, extra in rows:
            f.write("    {%d, 0x%08x, %d, %d, %d, %d, %d, 0x%x, 0x%x},\n" % (
                i, struct.unpack("<I", key)[0], at, n, place - start, -1 if after is None else after,
                extra, mask, h))
        f.write("};\n_Static_assert(%d <= QB_MAX_PLACES && %d <= QB_MAX_MARKS, \"too many\");\n"
                % (len(names), len(rows)))
        if anchors:
            for k, (_, b) in enumerate(anchors):
                f.write("static const uint8_t %s_str_%d[] = {\n" % (p, k))
                for i in range(0, len(b), 12):
                    f.write("    %s,\n" % ", ".join("0x%02x" % x for x in b[i:i + 12]))
                f.write("};\n")
            f.write("static const qb_string_mark %s_strings[] = {\n" % p)
            for k, (idx, b) in enumerate(anchors):
                f.write("    {%d, %d, %s_str_%d},\n" % (idx, len(b), p, k))
            f.write("};\n")
        f.write("static const qb_marks %s_to_find = {%s_names, %s_known, %d, %s_marks, %d, %s, %d};\n"
                % (p, p, p, len(names), p, len(rows),
                   p + "_strings" if anchors else "0", len(anchors)))
    print("%d addresses, %d marks%s" % (len(names), len(rows),
                                        "; fewer than two for " + ", ".join(poor) if poor else ""))


def read_marks(path):
    text = open(path).read()
    names = re.findall(r'^    "(\w+)",$', text, re.M)
    known = [int(x, 0) for x in re.findall(r"0x[0-9a-f]+", re.search(r"_known\[\] = \{([^}]*)\}", text).group(1))]
    rows = [[int(x, 0) for x in l.split(", ")] for l in re.findall(r"^    \{(\d+, 0x[0-9a-f]{8}, .*)\},$", text, re.M)]
    for row in rows:
        if len(row) == 8:
            row.insert(6, 0)  # older marks did not have a fixed offset
    strs = {int(k): bytes(int(x, 0) for x in re.findall(r"0x[0-9a-f]{2}", v))
            for k, v in re.findall(r"_str_(\d+)\[\] = \{([^}]*)\}", text)}
    smarks = [(int(of), strs[int(k)]) for of, k in re.findall(r"^    \{(\d+), \d+, \w+_str_(\d+)\},$", text, re.M)]
    return names, known, rows, smarks


def find(code, rows):
    """{index: {address: [marks that say so, and how many of them are not at a distance]}}"""
    out = defaultdict(lambda: defaultdict(lambda: [0, 0]))
    spans = defaultdict(list)
    for i, key, at, n, off, after, extra, mask, h in rows:
        p = places(code, (struct.pack("<I", key), at, n, mask, h))
        if len(p) != 1:
            continue
        a = p[0] + off
        if after >= 0:
            a += 4 + after + int.from_bytes(code[a:a + 4], "little", signed=True)
        a += extra
        prior = spans[i, a]
        if any(p[0] < end and start < p[0] + n for start, end in prior):
            continue
        prior.append((p[0], p[0] + n))
        out[i][a][0] += 1
        out[i][a][1] += after >= 0 or 0 <= off < n
    return out


def check(program, header, prefix, marks):
    mem, end = load(program)
    code = bytes(mem[:end])
    names, _, rows, smarks = read_marks(marks)
    truth, found = wanted(header, prefix, len(mem)), find(code, rows)
    anchors = defaultdict(set)
    for of, b in smarks:
        anchors[of].update(string_targets(code, mem, b))
    for of, candidates in anchors.items():
        if not candidates:
            continue
        matched = found[of]
        if len(candidates) == 1:
            at, = candidates
            matched[at][0] += 2
            matched[at][1] += 1
        else:
            for at in sorted(candidates):
                matched[at][0] += 1
                matched[at][1] += 1
    count = defaultdict(int)
    for i, key, at, n, off, after, extra, mask, h in rows:  # does each number lead where it is said to?
        p = places(code, (struct.pack("<I", key), at, n, mask, h))
        if after >= 0 and len(p) == 1 and not around_number(code, p[0] + off, after):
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


def combine(out, base, *others):
    """Merge the marks of several versions of one game into `out`. The first (`base`) names the
    places and gives the addresses; every version's marks are searched together, so their union
    covers more places, and agreement between marks of different versions is stronger."""
    names, known, rows, smarks = read_marks(base)
    for o in others:
        onames, _, orows, osmarks = read_marks(o)
        if onames != names:
            sys.exit("the marks name different places: %s" % o)
        rows += orows
        smarks += osmarks
    rows = list(dict.fromkeys(map(tuple, rows)))
    smarks = list(dict.fromkeys(smarks))
    p = re.search(r"char \*const (\w+)_names\[\]", open(base).read()).group(1)
    with open(out, "w") as f:
        f.write("/* Combined marks of several versions of one game, by tools/marks.py --combine.\n"
                " * Do not edit. SPDX-License-Identifier: GPL-3.0-or-later */\n#pragma once\n"
                '#include "../../payload/search.h"\n\n')
        f.write("static const char *const %s_names[] = {\n" % p)
        f.writelines('    "%s",\n' % n for n in names)
        f.write("};\nstatic const uint32_t %s_known[] = {\n" % p)
        f.writelines("    0x%x,\n" % v for v in known)
        f.write("};\n/* see qb_mark */\nstatic const qb_mark %s_marks[] = {\n" % p)
        for of, key, key_at, n, at, after, extra, mask, h in rows:
            f.write("    {%d, 0x%08x, %d, %d, %d, %d, %d, 0x%x, 0x%x},\n" %
                    (of, key, key_at, n, at, after, extra, mask, h))
        f.write("};\n_Static_assert(%d <= QB_MAX_PLACES && %d <= QB_MAX_MARKS, \"too many\");\n"
                % (len(names), len(rows)))
        if smarks:
            for k, (_, b) in enumerate(smarks):
                f.write("static const uint8_t %s_str_%d[] = {\n" % (p, k))
                for i in range(0, len(b), 12):
                    f.write("    %s,\n" % ", ".join("0x%02x" % x for x in b[i:i + 12]))
                f.write("};\n")
            f.write("static const qb_string_mark %s_strings[] = {\n" % p)
            for k, (of, b) in enumerate(smarks):
                f.write("    {%d, %d, %s_str_%d},\n" % (of, len(b), p, k))
            f.write("};\n")
        f.write("static const qb_marks %s_to_find = {%s_names, %s_known, %d, %s_marks, %d, %s, %d};\n"
                % (p, p, p, len(names), p, len(rows),
                   p + "_strings" if smarks else "0", len(smarks)))
    print("%d places, %d marks%s" % (len(names), len(rows),
                                      ", %d names" % len(smarks) if smarks else ""))


if __name__ == "__main__":
    if len(sys.argv) == 6 and sys.argv[1] == "--check":
        sys.exit(1 if check(*sys.argv[2:]) else 0)
    if len(sys.argv) >= 5 and sys.argv[1] == "--combine":
        combine(sys.argv[2], sys.argv[3], *sys.argv[4:])
        sys.exit(0)
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    make(*sys.argv[1:])
