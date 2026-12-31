/* How the payload reaches the game's memory: the real thing in game_memory.c, plain memory in the
 * tests. Everything here returns 0 when done.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
  int (*read)(uint64_t at, void *to, size_t n);
  int (*write)(uint64_t at, const void *from, size_t n);
} qb_memory;

/* Reads twice over different fillings: a read that quietly does nothing counts as failed. */
int read_surely(const qb_memory *m, uint64_t at, void *to, size_t n);
/* Writes, and reads back. */
int write_surely(const qb_memory *m, uint64_t at, const void *from, size_t n);
