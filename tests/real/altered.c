/* A changed copy of QSSR's library is refused, or what gets loaded of it is still the same.
 * usage: altered <file>. SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../core/library_build.h"
#include "../../core/qssr_library.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t right[QSSR_FILE_MOST];

/* 1: the header or a part that is loaded differs */
static int differs(const uint8_t *a, const uint8_t *b) {
  if (memcmp(a, b, 64))
    return 1;
  for (int i = 0; i < a[56]; i++) {
    uint64_t p[7];
    memcpy(p, a + 64 + 56 * i, sizeof p);
    uint32_t type = (uint32_t)p[0];
    int is_note = type == 4 || type == 0x6fffff00 || type == 0x6fffff01;
    if (!is_note && memcmp(a + 64 + 56 * i, b + 64 + 56 * i, 56))
      return 1;
    if (type == 1 && memcmp(a + p[1], b + p[1], p[4]))
      return 1;
  }
  return 0;
}

int main(int argc, char **argv) {
  static uint8_t file[2 << 20], opened[QSSR_FILE_MOST], out[2 << 20];
  static const qb_image image = {(const uint8_t *)"code", 4, (const uint8_t *)"data", 4};
  static const uint32_t sdk[2] = {1, 2};
  FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
  size_t len = f ? fread(file, 1, sizeof file, f) : 0;
  qb_library lib = {.file = right};
  if (qb_library_open(file, len, &lib) != QB_FILE_RIGHT)
    return puts("FAIL not QSSR's library"), 1;
  memset(right + QSSR_SDK_FILE_OFF, 0, 8);
  lib.file = opened;
  int bad = 0, taken = 0, n = 0;
  srand(5);
  for (size_t at = 0; at < len; at += at < 0x900 ? 1 : 1 + (size_t)rand() % 2500, n++) {
    uint8_t was = file[at];
    file[at] ^= at % 3 ? 1 << rand() % 8 : 0xff;
    if (qb_library_open(file, len, &lib) == QB_FILE_RIGHT) {
      taken++;
      memset(opened + QSSR_SDK_FILE_OFF, 0, 8);
      if (differs(right, opened))
        bad++, printf("FAIL a change at %zx is taken\n", at);
      else if (qb_library_place(&lib, &image, sdk, 7) || !qb_library_sign(&lib, out, sizeof out))
        bad++, printf("FAIL no copy can be made after a change at %zx\n", at);
    }
    file[at] = was;
  }
  for (size_t cut = 0; cut < len; cut += 9973)
    if (qb_library_open(file, cut, &lib) == QB_FILE_RIGHT)
      bad++, printf("FAIL cut at %zx it is taken\n", cut);
  printf("%s altered: %d changes, %d of no effect, the others refused\n", bad ? "FAIL" : "ok  ", n,
         taken);
  return bad != 0;
}
