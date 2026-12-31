/* The look at a new firmware (payload/firmware_check.c) at real system libraries in a pretend
 * kernel. usage: firmware <folder with libSceAgc.sprx, libSceAgcDriver.sprx ...>. In the place of a
 * file that is not in the folder comes a library that has all. SPDX-License-Identifier:
 * GPL-3.0-or-later */
#include "../../core/library_build.h"
#include "../../payload/firmware_check.h"
#include "../../payload/module.h"
#include "../../payload/needs.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define K(p) ((uint64_t)(uintptr_t)(p) | 0xffff000000000000ull)
static char out[1 << 16];
static size_t used;
static int kernel_fails_after = -1, wild;
static void say(const char *f, ...) {
  va_list a;
  va_start(a, f);
  used += (size_t)vsnprintf(out + used, sizeof out - used, f, a);
  va_end(a);
  out[used++] = '\n';
}
static struct {
  uint64_t at;
  size_t n;
} areas[4096];
static int nareas;
static void *area(size_t n) {
  void *p = calloc(1, n);
  areas[nareas].at = (uint64_t)(uintptr_t)p, areas[nareas++].n = n;
  return p;
}
static int allowed(uint64_t p, size_t n) {
  for (int i = 0; i < nareas; i++)
    if (p >= areas[i].at && p + n <= areas[i].at + areas[i].n)
      return 1;
  return 0;
}
static int kernel(uint64_t at, void *to, size_t n) {
  uint64_t p = at & 0xffffffffffffull;
  if (kernel_fails_after >= 0 && !kernel_fails_after--)
    return -1;
  if (!allowed(p, n)) {
    wild++;
    return -1;
  }
  memcpy(to, (void *)(uintptr_t)p, n);
  return 0;
}
static int game_fails_after = -1;
static int game(uint64_t at, void *to, size_t n) {
  if (game_fails_after >= 0 && !game_fails_after--)
    return -1;
  if (!allowed(at, n))
    return -1;
  memcpy(to, (void *)(uintptr_t)at, n);
  return 0;
}
enum { GRAPHICS, DRIVER, VIDEO, LIBC, KERNEL };
#include "../../payload/library_needs.h"
/* tables with every function there is a need for */
static uint64_t *has_all(void) {
  static const char own[][12] = {ALL_OWN_FUNCTIONS};
  enum { N = sizeof qssr_needs / sizeof *qssr_needs, M = sizeof own / 12 };
  uint64_t *t = area(TAB_COUNT * 8);
  uint8_t *symbols = area((N + M) * 24);
  char *names = area((N + M) * 16);
  for (uint32_t i = 0; i < N + M; i++) {
    uint32_t name = i * 16;
    uint64_t value = 0x100 + i;
    memcpy(names + name, i < N ? qssr_needs[i].name : own[i - N], 11);
    memcpy(symbols + 24 * i, &name, 4), memcpy(symbols + 24 * i + 8, &value, 8);
  }
  t[TAB_SYMBOLS] = K(symbols), t[TAB_SYMBOLS_LEN] = (N + M) * 24;
  t[TAB_NAMES] = K(names), t[TAB_NAMES_LEN] = (N + M) * 16;
  return t;
}
static int is_open_for = -1, was_told;
static int is_open(void) {
  if (is_open_for < 0 || (is_open_for && is_open_for--))
    return 1;
  was_told = 1;
  return 0;
}
static uint8_t *module(const char *folder, const char *file, const char *dir, uint64_t handle) {
  uint8_t *o = area(0x180);
  char *path = area(256);
  snprintf(path, 256, "%s%s", dir, file);
  uint64_t p = K(path);
  memcpy(o + 8, &p, 8);
  memcpy(o + 0x28, &handle, 8);
  char full[1024];
  snprintf(full, sizeof full, "%s/%s", folder, file);
  FILE *f = folder ? fopen(full, "rb") : 0;
  if (!f) {
    if (folder) {
      uint64_t base = (uint64_t)(uintptr_t)area(0x1000), t = K(has_all());
      memcpy(o + MOD_BASE, &base, 8), memcpy(o + MOD_TABLES, &t, 8);
    }
    return o;
  }
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  rewind(f);
  uint8_t *e = malloc((size_t)n);
  fread(e, 1, (size_t)n, f);
  fclose(f);
  uint64_t ph, end = 0, dyn = 0, dn = 0;
  uint16_t count;
  memcpy(&ph, e + 32, 8), memcpy(&count, e + 56, 2);
  uint8_t *m = area(0x400000);
  for (int i = 0; i < count; i++) {
    uint32_t type;
    uint64_t off, at, fs;
    uint8_t *q = e + ph + 56 * i;
    memcpy(&type, q, 4), memcpy(&off, q + 8, 8), memcpy(&at, q + 16, 8), memcpy(&fs, q + 32, 8);
    if ((type == 1 || type == 0x61000010) && fs)
      memcpy(m + at, e + off, fs), end = at + fs > end ? at + fs : end;
    if (type == 2)
      dyn = at, dn = fs;
  }
  uint64_t names = 0, symbols = 0, namesize = 0, next = ~0ull, t[12] = {0};
  for (uint64_t i = 0; i < dn / 16; i++) {
    uint64_t tag, v;
    memcpy(&tag, m + dyn + 16 * i, 8), memcpy(&v, m + dyn + 16 * i + 8, 8);
    if (tag == 5)
      names = v;
    if (tag == 6)
      symbols = v;
    if (tag == 10)
      namesize = v;
  }
  for (uint64_t i = 0; i < dn / 16; i++) {
    uint64_t tag, v;
    memcpy(&tag, m + dyn + 16 * i, 8), memcpy(&v, m + dyn + 16 * i + 8, 8);
    if ((tag == 5 || tag == 7 || tag == 0x17 || tag == 4 || tag == 0x6ffffef5) && v > symbols &&
        v < next)
      next = v;
  }
  t[5] = K(m + symbols), t[6] = (next - symbols) / 24 * 24, t[7] = K(m + names), t[8] = namesize;
  uint64_t *tables = area(sizeof t);
  memcpy(tables, t, sizeof t);
  uint64_t base = (uint64_t)(uintptr_t)m, tk = K(tables);
  memcpy(o + 0x30, &base, 8), memcpy(o + 0x148, &tk, 8);
  return o;
}
/* takes a function out of every library that has it; names: what to put back */
static int hide(uint8_t **all, const char *nid, char **names) {
  int n = 0;
  for (int m = 1; m < 6 && nid[0]; m++) {
    uint64_t *t = (uint64_t *)(uintptr_t)(*(uint64_t *)(all[m] + MOD_TABLES) & 0xffffffffffffull);
    uint8_t *symbols = (uint8_t *)(uintptr_t)(t[TAB_SYMBOLS] & 0xffffffffffffull);
    char *text = (char *)(uintptr_t)(t[TAB_NAMES] & 0xffffffffffffull);
    for (uint64_t i = 0; i < t[TAB_SYMBOLS_LEN] / 24 && n < 8; i++) {
      char *name = text + *(uint32_t *)(symbols + 24 * i);
      if (*(uint64_t *)(symbols + 24 * i + 8) && !strncmp(name, nid, 11))
        *name ^= 1, names[n++] = name;
    }
  }
  return n;
}
static int count;
#define firmware_check(r, p) firmware_check(r, p, &count)
int main(int argc, char **argv) {
  static const char *const files[] = {"libkernel.sprx", "libSceLibcInternal.sprx",
                                      "libSceVideoOut.sprx", "libSceAgcDriver.sprx",
                                      "libSceAgc.sprx"};
  const firmware_reader r = {kernel, game, is_open, say};
  uint8_t *process = area(0x1000), *last = module(0, "eboot.bin", "/app0/", 0), *all[6] = {last};
  /* the list's head: its second word is no pointer, as seen on 14.42 */
  uint64_t *head = area(0x180), first = K(head);
  head[0] = K(last), head[1] = 0x1234, head[5] = 0x4700000047;
  (void)argc;
  memcpy(process + 0x3e8, &first, 8);
  for (int i = 0; i < 5; i++) {
    uint8_t *o = module(argv[1], files[i], "/abc/common/lib/", 0x2001 + (uint64_t)i);
    uint64_t k = K(o);
    memcpy(last, &k, 8);
    all[i + 1] = last = o;
  }
  printf("graphics %d, verdict %d\n%s", firmware_has_graphics(&r, K(process)),
         firmware_check(&r, K(process)), out);
  int bad = wild;
  if (firmware_check(&r, K(process)) != CHECK_GOOD)
    bad++, puts("FAIL not good");
  /* every read fails once: an honest answer, and never "good" */
  for (int i = 0; i < 60; i++) {
    used = 0, kernel_fails_after = i;
    verdict v = firmware_check(&r, K(process));
    if (kernel_fails_after < 0 && v == CHECK_GOOD)
      bad++, printf("FAIL good although read %d failed\n", i);
    kernel_fails_after = -1;
  }
  for (int i = 0; i < 20; i++) {
    used = 0, game_fails_after = i;
    verdict v = firmware_check(&r, K(process));
    if (game_fails_after < 0 && v != CHECK_UNREADABLE)
      bad++, printf("FAIL %d although read %d of the code failed\n", v, i);
    game_fails_after = -1;
  }
  for (int i = 0; i < 40; i++) { /* the game ends at any moment */
    used = 0, is_open_for = i, was_told = 0;
    verdict v = firmware_check(&r, K(process));
    if (was_told != (v == CHECK_CLOSED) || (i < 7 && !was_told))
      bad++, printf("FAIL %d although the game ended after %d\n", v, i);
    is_open_for = -1;
  }
  for (int i = 0; i < 40; i++) { /* the same when one of our games is looked at */
    unsigned given = 9;
    used = 0, is_open_for = i, was_told = 0;
    verdict v = firmware_check_game(&r, K(process), &given);
    if (was_told != (v == CHECK_CLOSED) || given || (!i && !was_told))
      bad++, printf("FAIL %d for a game that ended after %d\n", v, i);
    is_open_for = -1;
  }
  for (int i = 1; i < 6; i++) { /* one library is not there yet */
    char *path = (char *)(uintptr_t)(*(uint64_t *)(all[i] + 8) & 0xffffffffffffull), c = path[16];
    path[16] ^= 1, used = 0;
    int v = firmware_check(&r, K(process)), has = firmware_has_graphics(&r, K(process));
    if (v != CHECK_NOT_LOADED || has != (i <= 3))
      bad++, printf("FAIL %d, %d without library %d\n", v, has, i);
    path[16] = c;
  }
  if (firmware_has_graphics(&r, K(process)) != 2)
    bad++, puts("FAIL not all libraries");
  char *own = (char *)(uintptr_t)(*(uint64_t *)(all[5] + 8) & 0xffffffffffffull), was = own[5];
  for (int is_own = 0; is_own < 2; is_own++) { /* the graphics library is the game's own */
    static const struct {
      const char *nid;
      verdict system, own, game;
      unsigned ours;
    } gone[] = {
        {"", CHECK_GOOD, CHECK_GOOD, CHECK_GOOD, 0},
        {"fxmF53LHALE", CHECK_GOOD, CHECK_GOOD, CHECK_GOOD, QB_STAND_IN_MOST},
        {"3sssb+7Wn9M", CHECK_GOOD, CHECK_GOOD, CHECK_GOOD, QB_STAND_IN_FIND},
        {"tU5e3f9gSiU", CHECK_GOOD, CHECK_GOOD, CHECK_GOOD, QB_STAND_IN_PRO},
        {"BfBDZGbti7A", CHECK_OLD_GRAPHICS, CHECK_OWN_LIBRARY, CHECK_OLD_GRAPHICS, 0},
        {"23LRUSvYu1M", CHECK_OLD_GRAPHICS, CHECK_OWN_LIBRARY, CHECK_OLD_GRAPHICS, 0},
        {"rDMyAf1Jhug", CHECK_MISSING, CHECK_MISSING, CHECK_MISSING, 0},
        {"wzvqT4UqKX8", CHECK_MISSING, CHECK_MISSING, CHECK_MISSING, 0},
    };
    own[5] = is_own ? 'X' : was; /* no longer in the system's folder */
    for (unsigned i = 0; i < sizeof gone / sizeof *gone; i++) {
      unsigned ours = 99;
      char *names[8];
      int n = hide(all, gone[i].nid, names);
      used = 0;
      verdict v = firmware_check(&r, K(process)), g = firmware_check_game(&r, K(process), &ours);
      if (v != (is_own ? gone[i].own : gone[i].system) || g != gone[i].game ||
          ours != gone[i].ours || (i && !n))
        bad++, printf("FAIL %d, %d, %u without %s, own %d\n", v, g, ours, gone[i].nid, is_own);
      while (n)
        *names[--n] ^= 1;
    }
  }
  own[5] = was;
  puts(bad ? "FAIL" : "ok   firmware: functions that are missing, and ours for them");
  static const char *const ours[] = {"libSceAgc.sprx", "libSceAgcDriver.prx", "libkernel.sprx",
                                     "libSceVideoOut.sprx", "libscelibcinternal.sprx"},
                           *const others[] = {"libScePlayGo.sprx",
                                              "libSceAppContent.sprx",
                                              "..",
                                              "libkernel_web.sprx",
                                              "libSceAgc",
                                              "libSceAgcVsh.sprx"};
  for (int i = 0; i < 5; i++)
    if (!firmware_reads(ours[i]))
      bad++, printf("FAIL %s is looked at\n", ours[i]);
  for (int i = 0; i < 6; i++)
    if (firmware_reads(others[i]))
      bad++, printf("FAIL %s is not looked at\n", others[i]);
  /* rubbish in each word of the objects: no read outside, no hang */
  for (int m = 0; m < 6; m++)
    for (int at = 0; at < 0x180; at += 8) {
      static const uint64_t junk[] = {0, 1, 0x4141414141414141ull, ~0ull, 0xffff000000000000ull};
      for (int j = 0; j < 5; j++) {
        uint64_t old;
        memcpy(&old, all[m] + at, 8), memcpy(all[m] + at, junk + j, 8);
        used = 0;
        firmware_check(&r, K(process));
        unsigned given = 9;
        used = 0;
        if (firmware_check_game(&r, K(process), &given) != CHECK_GOOD && given)
          bad++, puts("FAIL stand-ins for what could not be read");
        memcpy(all[m] + at, &old, 8);
      }
    }
  uint64_t loop = K(all[0]); /* a list without an end */
  memcpy(all[5], &loop, 8);
  used = 0;
  if (firmware_check(&r, K(process)) != CHECK_UNREADABLE)
    bad++, puts("FAIL an endless list");
  puts(bad ? "FAIL" : "ok   firmware: failures, rubbish and an endless list");
  return bad != 0;
}
