/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "map.h"
#include <string.h>

enum { SIZE = 0, LOW = 8, HIGH = 16, PROTECTION = 56, LEAST = 64, WRITE = 3, EXECUTE = 4 };

typedef struct {
  uint64_t low, high;
  int protection;
} part;

/* 1 = p is the entry at *i, and *i is at the next one */
static int next(const uint8_t *map, size_t len, size_t *i, part *p) {
  int size;
  if (*i + LEAST > len)
    return 0;
  memcpy(&size, map + *i + SIZE, 4);
  if (size < LEAST)
    return 0;
  memcpy(&p->low, map + *i + LOW, 8);
  memcpy(&p->high, map + *i + HIGH, 8);
  memcpy(&p->protection, map + *i + PROTECTION, 4);
  *i += (size_t)size;
  return 1;
}

uint32_t map_code_len(const uint8_t *map, size_t len, uint64_t base) {
  uint64_t end = base;
  size_t i = 0;
  part p;
  while (next(map, len, &i, &p))
    if (p.low == end && p.protection & EXECUTE)
      end = p.high;
  return end - base < 0x40000000 ? (uint32_t)(end - base) : 0;
}

long map_room_below(const uint8_t *map, size_t len, uint64_t at) {
  uint64_t from = 0, to = 0;
  size_t i = 0;
  part p;
  while (next(map, len, &i, &p)) {
    if ((p.protection & WRITE) != WRITE)
      continue;
    if (p.low != to)
      from = p.low;
    to = p.high;
    if (at > p.low && at <= p.high)
      return (long)(at - from);
  }
  return 0;
}
