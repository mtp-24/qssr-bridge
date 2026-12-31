/* What the player chose in each game, kept in a small text file: a line for each game, such as
 *   PPSA38500 qssr=on sharpness=30 size=900 buttons=off GTA 6
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>

typedef struct {
  int on;        /* 1, 0; -1: not chosen */
  int sharpness; /* in tenths; -1: not chosen */
  int size;      /* lines drawn; -1: not chosen */
  int buttons;   /* 1: L3 + D-pad is ours, 0: the game's; -1: not chosen */
} qb_settings;

#define QB_NOT_CHOSEN ((qb_settings){-1, -1, -1, -1})

qb_settings settings_load(const char *title); /* a file that can't be read is logged */
qb_settings settings_look(const char *title); /* and here it is not */
/* `over` with all of `s` that is chosen */
qb_settings settings_merge(qb_settings over, qb_settings s);

int settings_save(const char *title, const char *name, qb_settings s); /* 0 = done */

/* for the tests: the same with the file's text. put: 0 = done, or there is no room and nothing
 * changed */
qb_settings settings_find(const char *text, const char *title);
int settings_put(char *text, size_t room, const char *title, const char *name, qb_settings s);
