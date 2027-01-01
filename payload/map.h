/* Reads the system's list of a program's memory (KERN_PROC_VMMAP). Entries come in address order.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* The code that begins at `base`, up to the first gap or part that can't be executed */
uint32_t map_code_len(const uint8_t *map, size_t len, uint64_t base);
/* Readable and writable bytes below `at` without a gap */
long map_room_below(const uint8_t *map, size_t len, uint64_t at);
