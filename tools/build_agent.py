#!/usr/bin/env python3
"""Builds one game's agent: our code that runs inside the game.
usage: build_agent.py <games/name> <version> <out.h> [-DNAME=value ...]

It is linked for unused places inside the QSSR library (agent/agent.ld). The result is a C header with
our own bytes and the address of each function; nothing of Sony's or a game's is in it.
SPDX-License-Identifier: GPL-3.0-or-later"""
import os, re, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PSSR1 = "agent/pssr1.c"  # only for games whose agent.h includes agent/pssr1.h
SHARED = ["agent/qssr.c", "agent/button.c", "agent/command_check.c", "agent/string.c"]
FLAGS = ("-target x86_64-unknown-linux-gnu -ffreestanding -fno-builtin -fPIC -fvisibility=hidden "
         "-fno-stack-protector -fno-jump-tables -fno-asynchronous-unwind-tables -ffunction-sections "
         "-march=znver2 -Oz -std=gnu11 -Wall -Wextra -Werror").split()
ROOM = {"text": 0x30000 - 0x2D400, "rodata": 0xB4000 - 0xB1C00}
NO_LOADER_WORK = {"R_X86_64_PC32", "R_X86_64_PLT32"}


def tool(name):
    for folder in (os.environ.get("LLVM_BIN"), "/opt/homebrew/opt/llvm/bin", "/opt/homebrew/bin"):
        if folder and (Path(folder) / name).exists():
            return str(Path(folder) / name)
    return shutil.which(name) or sys.exit(f"{name} not found: install LLVM or set LLVM_BIN")


def run(*command):
    r = subprocess.run([str(c) for c in command], capture_output=True, text=True, cwd=ROOT)
    if r.returncode or "warning" in r.stderr:
        sys.exit(f"failed: {' '.join(map(str, command))[:300]}\n{r.stdout}{r.stderr}")
    return r.stdout


def c_bytes(name, data):
    rows = (", ".join(f"0x{b:02x}" for b in data[i:i + 16]) for i in range(0, len(data), 16))
    return f"static const unsigned char {name}[] = {{\n  " + ",\n  ".join(rows) + "};\n"


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    game, version, out, defines = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3]), sys.argv[4:]
    header = ROOT / game / f"build_{version}.h"
    if not header.exists():
        sys.exit(f"{header} does not exist")
    own = (ROOT / game / "agent.c").read_text()
    ours = [str(game / "agent.c")]
    if "agent/pssr1.h" in own + (ROOT / game / "agent.h").read_text():
        ours.append(PSSR1)
        own += (ROOT / PSSR1).read_text()
    with tempfile.TemporaryDirectory() as folder:
        folder, objects = Path(folder), []
        for source in SHARED + ours:
            obj = folder / (source.replace("/", "_").replace("\\", "_") + ".o")
            objects.append(obj)
            run(tool("clang"), *FLAGS, "-Iagent/include", f'-DQB_BUILD_HEADER="{header}"', *defines,
                "-c", source, "-o", obj)
            kinds = set(re.findall(r"R_X86_64_\w+", run(tool("llvm-readelf"), "-r", obj)))
            if kinds - NO_LOADER_WORK:
                sys.exit(f"{source} needs the loader's help ({kinds - NO_LOADER_WORK}): no tables of "
                         "pointers in the agent")
        names = re.findall(r"^(?:int|void \*?)\s*\*?(\w+)\(", own, re.M)
        elf = folder / "agent.elf"
        run(tool("ld.lld"), "-m", "elf_x86_64", "-static", "-e", names[0], "--gc-sections",
            *(f"--undefined={n}" for n in names), "-T", "agent/agent.ld", *objects, "-o", elf)
        parts = {}
        for part in ROOM:
            run(tool("llvm-objcopy"), "-O", "binary", f"--only-section=.{part}", elf, folder / part)
            parts[part] = (folder / part).read_bytes()
        symbols = dict(reversed(line.split()[::2]) for line in run(tool("llvm-nm"), elf).splitlines())
    text = ["/* Made by tools/build_agent.py. Do not edit. */\n"]
    text += [c_bytes(f"agent_{part}", data) for part, data in parts.items()]
    text += [f"#define AT_{n} 0x{int(symbols[n], 16):x}u\n" for n in names]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("".join(text))
    used = ", ".join(f"{part} {len(d)} of {ROOM[part]} bytes" for part, d in parts.items())
    print(f"{game.name} {version}: {used}")


if __name__ == "__main__":
    main()
