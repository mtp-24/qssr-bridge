/* The user's library file, and the copy made from it for one game.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "game.h"

#define USER_FILE     QB_FOLDER "/libScePsmlMfsr2b.prx"
#define USER_FILE_TOO QB_FOLDER "/libScePsmlMfsr2b.sprx" /* if the other is not there */
#define COPY_NAME     "libScePsmlMfsr2b.sprx"

/* 0 = it is the right one, else what to tell the user */
const char *store_check(void);
int store_changed(void); /* since the last call: the file came, went or is another one */
/* Makes the copy, with the game's SDK words and the stand-ins (QB_STAND_IN_...) it needs, every
 * time anew, alone in a folder. 0 = done; *folder: that folder */
const char *store_build(const qb_game *g, const uint32_t sdk[2], unsigned stand_ins,
                        const char **folder);
