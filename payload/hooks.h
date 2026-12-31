/* The pointers in the game that lead to our agent.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "game.h"

/* Do all hold what they should? stock[]: that value for each. 0 = yes, else why not. */
const char *hooks_check(const qb_game *g, const qb_place *p, const uint64_t *stock);
/* All in, in order, the controller read last. 0 = done. *left: some could not be put back. */
const char *hooks_install(const qb_game *g, const qb_place *p, const uint64_t *stock,
                          uint64_t library, int *left);
/* The system may fill in the game's imports again when a library is loaded later: ours go back,
 * only over the very value that was there. Another mod on top of our controller hook is left alone.
 * Call once a second. -1: something unknown is there. */
int hooks_look_after(const qb_game *g, const qb_place *p, const uint64_t *stock,
                     const uint64_t *real, uint64_t library);
