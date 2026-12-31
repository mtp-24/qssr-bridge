/* Facts read from the running program itself, so that they need not be written down for each game.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "game.h"

/* The SDK the program says it was made with; the library's copy must say the same. 0 = found. */
int program_sdk(const qb_place *p, uint32_t near, uint32_t sdk[2]);

/* An import slot normally holds `function`. Two more things are as good as that. */
enum {
  IMPORT_ODD,        /* something else */
  IMPORT_LINKED,     /* `function` */
  IMPORT_NOT_LINKED, /* the program's own "link me at the first call" stub: nobody has called it */
  IMPORT_ANSWERS_0,  /* a "return 0" that a backport put there, for a hook that allows it */
};
/* *stock: what the slot should hold without us. function: 0 = the library is not there */
int program_import(const qb_place *p, const qb_hook *h, uint64_t function, uint64_t *stock);
