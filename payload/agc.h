/* Where the game's own libSceAgc keeps what QSSR depends on. Games can bring another build of this
 * library than the console's (backports do), so it is read from the library's code, not from a
 * list of builds. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../agent/qb_agent.h"
#include "memory.h"

#define AGC_LIBRARY "libSceAgc.sprx"
#define AGC_INIT    "23LRUSvYu1M" /* sceAgcInit */

/* base: the library's start; init: its sceAgcInit. 0 = found, else why not. */
const char *agc_find(const qb_memory *code, uint64_t base, uint64_t init, qb_agc_places *places);
