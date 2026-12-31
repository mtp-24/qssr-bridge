#!/usr/bin/env python3
"""Keeps out what must not be in this repository, and catches half-filled game descriptions.
SPDX-License-Identifier: GPL-3.0-or-later"""
import re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TEXT = {".c", ".h", ".py", ".sh", ".md", ".ld", ".json", ".yml", ".html", ""}
REQUIRED = ("name title version imports spare_off image state_len hooks nhooks setup_off "
            "fill_state early tick").split()
problems = []


def files():
    for p in sorted(ROOT.rglob("*")):
        parts = p.relative_to(ROOT).parts
        if p.is_file() and parts[0] not in ("build", ".git") and p.name != ".DS_Store":
            yield p


for p in files():
    name, data = p.relative_to(ROOT), p.read_bytes()
    if p.suffix not in TEXT:
        problems.append(f"{name}: only source and text belong here")
    if data[:4] in (b"\x7fELF", b"\x4f\x15\x3d\x1d", b"\x54\x14\xf5\xee") or b"\0" in data:
        problems.append(f"{name}: a binary file")
        continue
    text = data.decode()
    if re.search(r"/Users/|/home/\w", text) and name.name != "lint.py":
        problems.append(f"{name}: a path of somebody's computer")
    if re.search(r"\b(192\.168|10\.\d+|172\.(1[6-9]|2\d|3[01]))\.\d+\.\d+\b", text):
        problems.append(f"{name}: a home network address")
    if p.suffix in (".c", ".h", ".py", ".sh", ".ld", ".html") and "SPDX-License-Identifier" not in text:
        problems.append(f"{name}: no SPDX line")
    if p.suffix in (".c", ".h"):
        for i, line in enumerate(text.splitlines(), 1):
            if len(line) > 100:
                problems.append(f"{name}:{i}: longer than 100 columns")
for p in sorted(ROOT.glob("games/*/game*.[ch]")):
    name, text = p.relative_to(ROOT), p.read_text()
    for body in re.findall(r"const qb_game \w+ = \{(.*?)\n\};", text, re.S):
        for field in REQUIRED:
            if not re.search(rf"\.{field} =", body):
                problems.append(f"{name}: .{field} is not set; write 0 and why if it is not used")
    if "ptrace" in text or "ptrace" in (p.parent / "agent.c").read_text():
        problems.append(f"{name}: a game is never attached to")
print("\n".join(problems) or "lint: clean")
sys.exit(bool(problems))
