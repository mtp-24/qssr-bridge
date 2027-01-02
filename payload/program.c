/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "program.h"
#include <string.h>

enum {
  SEARCH = 0x20000, /* the program's parameters lie shortly after its import slots */
  PIECE = 0x200,
  /* in the parameters: their size (8 bytes), "ORBI", a count, the two words */
  MAGIC = 8,
  WORDS = 0x10,
  NEEDED = 0x18,
  LEAST = 0x20,
  MOST = 0x200,
};

static int is_parameters(const uint8_t *b, uint32_t sdk[2]) {
  uint64_t size;
  memcpy(&size, b, 8);
  memcpy(sdk, b + WORDS, 8);
  return !memcmp(b + MAGIC, "ORBI", 4) && size >= LEAST && size <= MOST && (sdk[0] & 0xffff) == 1 &&
         sdk[0] >> 16 && sdk[1] >> 24;
}

int program_sdk(const qb_place *p, uint32_t near, uint32_t sdk[2]) {
  uint8_t b[PIECE + NEEDED];
  uint32_t from = near & ~7u;
  for (uint32_t i = 0; i < SEARCH; i += PIECE) {
    if (read_surely(p->data, p->base + from + i, b, sizeof b))
      return -1;
    for (uint32_t k = 0; k < PIECE; k += 8)
      if (is_parameters(b + k, sdk))
        return 0;
  }
  return -1;
}

int program_import(const qb_place *p, const qb_hook *h, uint64_t function, uint64_t *stock) {
  enum { BEFORE = 6 };
  uint8_t c[BEFORE + 3];
  uint64_t slot = p->base + h->off, now = 0;
  int32_t distance;
  *stock = function;
  if (read_surely(p->data, slot, &now, 8))
    return IMPORT_ODD;
  if (function && now == function)
    return IMPORT_LINKED;
  /* below its writable part, where the slots are, the program is code and constants */
  if (now < p->base + BEFORE || now >= slot || read_surely(p->code, now - BEFORE, c, sizeof c))
    return IMPORT_ODD;
  memcpy(&distance, c + 2, 4);
  /* jmp [slot], and the slot leads to the instruction after it */
  int links_itself = c[0] == 0xff && c[1] == 0x25 && now + (uint64_t)(int64_t)distance == slot;
  /* a backport may put its own function here, not only a "return 0": the import table already
   * told us this slot is the one we want */
  if (!links_itself && !h->may_answer_0)
    return IMPORT_ODD;
  *stock = now;
  return links_itself ? IMPORT_NOT_LINKED : IMPORT_BACKPORT;
}
