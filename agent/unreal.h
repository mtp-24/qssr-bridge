/* Unreal Engine's settings ("console variables"), alike in the games studied so far.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

/* Six decimals are more than these settings need. */
static inline void unreal_number(uint16_t *text, float v) {
  uint16_t digits[20];
  uint64_t n = (uint64_t)((v < 0 ? -(double)v : (double)v) * 1e6 + .5);
  int k = 0;
  if (v < 0)
    *text++ = '-';
  do {
    if (k == 6)
      digits[k++] = '.';
    digits[k++] = (uint16_t)('0' + n % 10);
    n /= 10;
  } while (n || k < 8);
  while (k)
    *text++ = digits[--k];
  *text = 0;
}

/* The game's own "set". It refuses if somebody more important set the value last, so that is
 * cleared first, and put back afterwards: the game must still be able to change it.
 * set_at: where "set" is in the setting's table. flags_at: in the setting; the top byte is who set
 * it last. by: who we say we are. */
static inline void unreal_put(void *setting, uint32_t set_at, uint32_t flags_at, uint32_t by,
                              float v, uint32_t old_flags) {
  uint16_t text[24];
  volatile uint32_t *flags = (volatile uint32_t *)((uint8_t *)setting + flags_at);
  unreal_number(text, v);
  *flags &= 0xffffff;
  /* the last argument is only there since Unreal 5.5 or so: a tag, 0 for none */
  (*(void (**)(void *, const uint16_t *, uint32_t, uint64_t))(*(uint8_t **)setting + set_at))(
      setting, text, by, 0);
  *flags = (*flags & 0xffffff) | (old_flags & 0xff000000);
}
