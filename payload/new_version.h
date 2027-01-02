/* A version of a game that nobody has added yet: QSSR stays off, and the payload looks for the
 * game's known places in it, by reading only. What it finds is shown on the settings page as part
 * of the report. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "game.h"

/* Is the game that runs worth a look? Yes if its number of imports or the version the console gives
 * it is none we know, or if it is from a region we have not tried. 0 also if that can't be told, or
 * if the game brings no marks. Failed checks trigger a look even for a known version. */
int new_version_is(const qb_game *g, const char *title, int failed_checks);
/* Takes a minute at most. `go_on` is called often; it answers 0 once the game is being closed, or
 * leaves for good. 1 = it is a new version, now or by an earlier look; 0 = it was not looked at, or
 * it is the program we know. */
int new_version_look(const qb_game *g, const char *title, int (*go_on)(void));
void new_version_begin(void); /* when another game starts */
const char *new_version_report(void); /* lines; "" = nothing to report */
