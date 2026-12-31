#!/usr/bin/env python3
"""Puts the settings page into the payload as bytes.
usage: embed_page.py <page.html> <out.c>
SPDX-License-Identifier: GPL-3.0-or-later"""
import sys
from pathlib import Path

data = Path(sys.argv[1]).read_bytes()
rows = ("".join(f"{b}," for b in data[i:i + 24]) for i in range(0, len(data), 24))
Path(sys.argv[2]).write_text(
    "/* Made by tools/embed_page.py from payload/page.html. Do not edit. */\n"
    '#include "../payload/web.h"\n'
    "const unsigned char web_page[] = {\n" + "\n".join(rows) + "\n};\n"
    "const size_t web_page_len = sizeof web_page;\n")
print(f"the settings page: {len(data)} bytes")
