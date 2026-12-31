#!/usr/bin/env python3
"""Builds agent/stand_ins.c for the unused gap behind the QSSR library's code.
usage: build_stand_ins.py <out.h>
SPDX-License-Identifier: GPL-3.0-or-later"""
import re, sys, tempfile
from pathlib import Path

sys.argv, out = sys.argv[:1], Path(sys.argv[1])
from build_agent import FLAGS, ROOT, c_bytes, run, tool

facts = dict(re.findall(r"#define (QSSR_STAND_INS\w*)\s+(0x\w+)u", (ROOT / "core/qssr_library.h").read_text()))
start, end = int(facts["QSSR_STAND_INS"], 16), int(facts["QSSR_STAND_INS_END"], 16)
names = re.findall(r"^\S.*?\*?(stand_in_\w+)\(", (ROOT / "agent/stand_ins.c").read_text(), re.M)
with tempfile.TemporaryDirectory() as folder:
    obj, elf, raw = (Path(folder) / n for n in ("a.o", "a.elf", "a.bin"))
    run(tool("clang"), *FLAGS, "-fno-vectorize", "-falign-functions=1", "-c", "agent/stand_ins.c", "-o", obj)
    if "R_X86_64" in run(tool("llvm-readelf"), "-r", obj):
        sys.exit("the stand-ins must not need anything else")
    run(tool("ld.lld"), "-m", "elf_x86_64", "-static", "-e", names[0], "--image-base=0", f"-Ttext={start:#x}", obj, "-o", elf)
    run(tool("llvm-objcopy"), "-O", "binary", "--only-section=.text", elf, raw)
    code = raw.read_bytes()
    symbols = dict(reversed(line.split()[::2]) for line in run(tool("llvm-nm"), elf).splitlines())
if start + len(code) > end:
    sys.exit(f"the stand-ins need {len(code)} bytes, there are {end - start}")
text = "/* Made by tools/build_stand_ins.py. Do not edit. */\n" + c_bytes("stand_in_code", code)
text += "".join(f"#define AT_{n} 0x{int(symbols[n], 16):x}u\n" for n in names)
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(text)
print(f"stand-ins: {len(code)} of {end - start} bytes")
