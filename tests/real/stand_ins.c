/* Our stand-ins against the console's own functions, in lists of all lengths and values.
 * usage: stand_ins <libSceLibcInternal.sprx>. SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../build/stand_ins.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

typedef uint32_t (*most)(const uint32_t *, const uint32_t *);
typedef const uint64_t *(*find)(const uint64_t *, const uint64_t *, uint64_t);

int main(int argc, char **argv) {
  static uint8_t e[8 << 20];
  static uint32_t a[600];
  static uint64_t b[600];
  FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
  uint64_t headers, their_most = 0, their_find = 0, names = 0, symbols = 0;
  uint16_t count;
  if (!f || !fread(e, 1, sizeof e, f) ||
      memcmp(e,
             "\x7f"
             "ELF",
             4)) {
    puts("SKIPPED: no plain libSceLibcInternal.sprx");
    return 0;
  }
  uint8_t *m = mmap(0, 16 << 20, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_ANON | MAP_PRIVATE, -1, 0),
          *ours = m + (15 << 20);
  memcpy(&headers, e + 32, 8), memcpy(&count, e + 56, 2);
  for (int i = 0; i < count; i++) {
    uint8_t *p = e + headers + 56 * i;
    uint64_t v[4]; /* offset, address, -, size */
    memcpy(v, p + 8, sizeof v);
    if ((*p == 1 && !p[3] || *(uint32_t *)p == 0x61000010) && v[3])
      memcpy(m + v[1], e + v[0], v[3]);
    if (*(uint32_t *)p == 2)
      for (uint64_t *t = (uint64_t *)(e + v[0]); *t; t += 2)
        *t == 5 ? names = t[1] : *t == 6 ? symbols = t[1] : 0;
  }
  for (uint8_t *s = m + symbols; !their_most || !their_find; s += 24) {
    const char *name = (char *)m + names + *(uint32_t *)s;
    if (!strncmp(name, "fxmF53LHALE", 11))
      their_most = *(uint64_t *)(s + 8);
    if (!strncmp(name, "3sssb+7Wn9M", 11))
      their_find = *(uint64_t *)(s + 8);
  }
  memcpy(ours, stand_in_code, sizeof stand_in_code);
  most m1 = (most)(m + their_most), m2 = (most)ours;
  find f1 = (find)(m + their_find), f2 = (find)(ours + AT_stand_in_find - AT_stand_in_most);
  int bad = 0, n = 0;
  srand(7);
  /* the console's "most" reads the first number in any case: it is never asked about none */
  for (int len = 1; len < 400; len++)
    for (int k = 0; k < 100; k++, n++) {
      int at = rand() % 80, few = k % 2;
      for (int i = 0; i < 600; i++)
        a[i] = few ? rand() % 5 : (uint32_t)rand() * 3u, b[i] = rand() % (few ? 9 : 900);
      uint64_t want = rand() % (few ? 10 : 950);
      bad += m1(a + at, a + at + len) != m2(a + at, a + at + len);
      bad += f1(b + at, b + at + len, want) != f2(b + at, b + at + len, want);
    }
  bad += f1(b, b, 1) != f2(b, b, 1);
  bad += ((int (*)(void))(ours + AT_stand_in_is_pro - AT_stand_in_most))() != 0;
  printf("%s stand-ins: %d lists, %d answers differ from the console's\n", bad ? "FAIL" : "ok  ", n,
         bad);
  return bad != 0;
}
