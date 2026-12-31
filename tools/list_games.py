#!/usr/bin/env python3
"""Writes the list of all games: one entry for each games/*/game*.c.
usage: list_games.py <out.c>
SPDX-License-Identifier: GPL-3.0-or-later"""
import re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
names = []
for source in sorted(ROOT.glob("games/*/game*.c")):
    found = re.findall(r"^(?:const qb_game|#define QB_GAME) (qb_game_\w+)", source.read_text(), re.M)
    if not found:
        sys.exit(f"{source}: neither 'const qb_game ...' nor '#define QB_GAME ...' in it")
    names += found
text = "/* Made by tools/list_games.py. Do not edit. */\n#include \"../payload/game.h\"\n"
text += "".join(f"extern const qb_game {n};\n" for n in names)
text += "const qb_game *const qb_games[] = {" + "".join(f"&{n}, " for n in names) + "0};\n"
Path(sys.argv[1]).write_text(text)
print(f"{len(names)} game versions: {', '.join(names)}")
