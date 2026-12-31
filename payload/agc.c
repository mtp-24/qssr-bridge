/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "agc.h"
#include <string.h>

/* sceAgcInit checks its caller and jumps to the real start-up function. That one looks at five
 * things to see whether there is anything left to do. These are the instructions that name them,
 * the same in the console's library (14.42) and in the one that backports bring. */
enum {
  JUMP = 0x56,
  LOADS_VERSION = 0x89,
  LOADS_SECOND = 0x9f,
  TESTS_READY = 0x4cd,
  TESTS_FRESH = 0x4e5,
  START_UP_LEN = 0x500,
  /* how far apart they are in both */
  SECOND = 0x50,
  READY = 0xbc,
  LIST = 0xe4,
  FRESH = -0x11fd3,
  LIBRARY_MAX = 0x100000,
};

static uint32_t target(const uint8_t *code, uint32_t at, uint32_t next, uint32_t off) {
  int32_t distance;
  memcpy(&distance, code + off, 4);
  return at + next + (uint32_t)distance;
}

const char *agc_find(const qb_memory *code, uint64_t base, uint64_t init, qb_agc_places *p) {
  static const char other[] = "the graphics library is of an unknown kind. QSSR stays off";
  static const char unread[] = "the graphics library can't be read. QSSR stays off";
  uint8_t c[START_UP_LEN];
  uint32_t at = (uint32_t)(init - base);
  if (init < base || init - base >= LIBRARY_MAX)
    return other;
  if (read_surely(code, init + JUMP, c, 5))
    return unread;
  if (c[0] != 0xe9)
    return other;
  at = target(c, at + JUMP, 5, 1);
  if (at >= LIBRARY_MAX)
    return other;
  if (read_surely(code, base + at, c, sizeof c))
    return unread;

  const uint8_t *version = c + LOADS_VERSION, *second = c + LOADS_SECOND;
  const uint8_t *ready = c + TESTS_READY, *fresh = c + TESTS_FRESH;
  /* mov eax, [version]; mov ecx, [second]; cmp byte [ready], 0; je */
  if (memcmp(version, "\x8b\x05", 2) || memcmp(second, "\x8b\x0d", 2) ||
      memcmp(ready, "\x80\x3d", 2) || memcmp(ready + 6, "\x00\x0f\x84", 3))
    return other;
  /* cmp byte [fresh], 0; je - or the same question the other way round: 1; jne */
  if (memcmp(fresh, "\x80\x3d", 2) ||
      (memcmp(fresh + 6, "\x00\x0f\x84", 3) && memcmp(fresh + 6, "\x01\x0f\x85", 3)))
    return other;
  *p = (qb_agc_places){
      .version = target(version, at + LOADS_VERSION, 6, 2),
      .second = target(second, at + LOADS_SECOND, 6, 2),
      .ready = target(ready, at + TESTS_READY, 7, 2),
      .fresh = target(fresh, at + TESTS_FRESH, 7, 2),
  };
  p->list = p->version + LIST;
  p->code_end = p->fresh & ~0xfffu;
  if (p->version >= LIBRARY_MAX || p->second != p->version + SECOND ||
      p->ready != p->version + READY || p->fresh != p->version + (uint32_t)FRESH ||
      p->code_end <= at + START_UP_LEN)
    return other;
  return 0;
}
