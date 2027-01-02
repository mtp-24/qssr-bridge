/* What the settings page shows and changes: the same settings as the buttons, for every game.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "game.h"
#include "settings.h"

typedef struct {
  const qb_game *game;
  const char *title; /* the one that runs: game->title, or another region's */
  qb_settings chosen;
  const qb_state *state; /* as last read */
  int rate;              /* pictures a second; -1: not known */
  int waits;             /* 1: a change is on its way into the game */
} menu_live;

/* The game that runs, and what makes a change in it (0 = saved). 0, 0: none runs. Both must stay
 * valid until the next call. */
void menu_game(const menu_live *live, int (*change)(qb_settings));

/* The game that was chosen, even before QSSR gets in or after it is refused: its name and the
 * running title id. Pointers must stay valid until the next call. */
void menu_seen(const char *name, const char *title);

/* The page's data as JSON. Answers its length, or 0 if there is no room. */
size_t menu_json(char *to, size_t room);

/* One setting: `name` is "on" (0, 1), "buttons" (0, 1), "sharpness" (0 to 100, in tens) or "size"
 * (one of the game's). With the title "firmware", "again" (1) looks at a new firmware once more.
 */
enum { MENU_DONE, MENU_WRONG, MENU_NOT_SAVED };
int menu_set(const char *title, const char *name, int value);
