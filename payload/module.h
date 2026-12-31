/* The kernel's objects for what a program has loaded, as the SDK knows them on all firmwares from
 * 1.00 to 14.42; seen to be right on 4.03 and 14.42. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

enum {
  PROC_LOADED = 0x3e8, /* in the process: leads to the list's head, and that to the first module */
  /* one module */
  MOD_NEXT = 0,
  MOD_PATH = 8,
  MOD_HANDLE = 0x28,
  MOD_BASE = 0x30,
  MOD_TABLES = 0x148,
  MOD_SIZE = 0x180,
  /* in its tables, in 8-byte steps */
  TAB_SYMBOLS = 5,
  TAB_SYMBOLS_LEN,
  TAB_NAMES,
  TAB_NAMES_LEN,
  TAB_IMPORTS,
  TAB_IMPORTS_LEN,
  TAB_COUNT = 12,
};
