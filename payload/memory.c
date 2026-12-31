/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "memory.h"
#include <string.h>

enum { PIECE = 0x200 };

int read_surely(const qb_memory *m, uint64_t at, void *to, size_t n) {
  uint8_t a[PIECE], b[PIECE], *out = to;
  while (n) {
    size_t k = n < PIECE ? n : PIECE;
    memset(a, 0x00, k);
    memset(b, 0xff, k);
    if (m->read(at, a, k) || m->read(at, b, k) || memcmp(a, b, k))
      return -1;
    memcpy(out, a, k);
    at += k, out += k, n -= k;
  }
  return 0;
}

int write_surely(const qb_memory *m, uint64_t at, const void *from, size_t n) {
  uint8_t back[PIECE];
  const uint8_t *in = from;
  while (n) {
    size_t k = n < PIECE ? n : PIECE;
    for (size_t i = 0; i < k; i++)
      back[i] = (uint8_t)~in[i];
    if (m->write(at, in, k) || m->read(at, back, k) || memcmp(back, in, k))
      return -1;
    at += k, in += k, n -= k;
  }
  return 0;
}
