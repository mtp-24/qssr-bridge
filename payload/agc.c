/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "agc.h"
#include <string.h>

/* sceAgcInit checks its caller and jumps to the real start-up function. That one looks at five
 * things to see whether there is anything left to do. These are the instructions that name them. */
typedef struct {
  uint32_t jump, loads_version, loads_second, tests_ready, tests_fresh;
  int32_t fresh; /* how far that is from the version */
} start_up;
static const start_up known[] = {
    /* firmwares 12.40 to 14.42, and newer backports */
    {0x56, 0x89, 0x9f, 0x4cd, 0x4e5, -0x11fd3},
    /* the one that other backports bring */
    {0x4c, 0x85, 0x94, 0xbdc, 0xbf0, -0x11ff3},
};
enum {
  START_UP_LEN = 0xc00,
  /* how far apart they are in all */
  SECOND = 0x50,
  READY = 0xbc,
  LIST = 0xe4,
  LIBRARY_MAX = 0x100000,
};

static uint32_t target(const uint8_t *code, uint32_t at, uint32_t next, uint32_t off) {
  int32_t distance;
  memcpy(&distance, code + off, 4);
  return at + next + (uint32_t)distance;
}

/* Is the start-up at `at` of this kind? c: its code */
static int fits(const start_up *k, const uint8_t *c, uint32_t at, qb_agc_places *p) {
  const uint8_t *version = c + k->loads_version, *second = c + k->loads_second;
  const uint8_t *ready = c + k->tests_ready, *fresh = c + k->tests_fresh;
  /* mov eax, [version]; mov ecx, [second]; cmp byte [ready], 0; je */
  if (memcmp(version, "\x8b\x05", 2) || memcmp(second, "\x8b\x0d", 2) ||
      memcmp(ready, "\x80\x3d", 2) || memcmp(ready + 6, "\x00\x0f\x84", 3))
    return 0;
  /* cmp byte [fresh], 0; je - or the same question the other way round: 1; jne. The jump can be a
   * short one. */
  if (memcmp(fresh, "\x80\x3d", 2) ||
      (memcmp(fresh + 6, "\x00\x0f\x84", 3) && memcmp(fresh + 6, "\x01\x0f\x85", 3) &&
       memcmp(fresh + 6, "\x00\x74", 2)))
    return 0;
  *p = (qb_agc_places){
      .version = target(version, at + k->loads_version, 6, 2),
      .second = target(second, at + k->loads_second, 6, 2),
      .ready = target(ready, at + k->tests_ready, 7, 2),
      .fresh = target(fresh, at + k->tests_fresh, 7, 2),
  };
  p->list = p->version + LIST;
  p->code_end = p->fresh & ~0xfffu;
  return p->version < LIBRARY_MAX && p->second == p->version + SECOND &&
         p->ready == p->version + READY && p->fresh == p->version + (uint32_t)k->fresh &&
         p->code_end > at + START_UP_LEN;
}

const char *agc_find(const qb_memory *code, uint64_t base, uint64_t init, qb_agc_places *p) {
  static const char other[] = "the graphics library is of an unknown kind. QSSR stays off";
  static const char unread[] = "the graphics library can't be read. QSSR stays off";
  uint8_t c[START_UP_LEN], jump[5];
  if (init < base || init - base >= LIBRARY_MAX)
    return other;
  for (unsigned i = 0; i < sizeof known / sizeof *known; i++) {
    uint32_t from = (uint32_t)(init - base) + known[i].jump;
    if (read_surely(code, base + from, jump, sizeof jump))
      return unread;
    uint32_t at = target(jump, from, 5, 1);
    if (jump[0] != 0xe9 || at >= LIBRARY_MAX)
      continue;
    if (read_surely(code, base + at, c, sizeof c))
      return unread;
    if (fits(&known[i], c, at, p))
      return 0;
  }
  memset(p, 0, sizeof *p);
  return other;
}
