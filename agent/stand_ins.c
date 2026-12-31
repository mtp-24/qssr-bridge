/* Three system functions that QSSR calls and older firmwares don't have. They go into our copy of
 * the library, and only where the console has none (core/library_build.c). What each of them does
 * was found by rdmrocha for VI.QSSR (THIRD_PARTY_NOTICES.md); the code is our own, short because
 * there is little room. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>

/* the largest number of a list */
uint32_t stand_in_most(const uint32_t *at, const uint32_t *end) {
  uint32_t most = 0;
  for (; at != end; at++)
    if (*at > most)
      most = *at;
  return most;
}

/* where a number is in a list; its end if it is not there */
const uint64_t *stand_in_find(const uint64_t *at, const uint64_t *end, uint64_t number) {
  while (at != end && *at != number)
    at++;
  return at;
}

/* is this a PS5 Pro? One has a firmware that can answer itself */
int stand_in_is_pro(void) {
  return 0;
}
