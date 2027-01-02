/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "firmware_check.h"
#include "../core/library_build.h"
#include "agc.h"
#include "module.h"
#include "needs.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

enum { GRAPHICS, DRIVER, VIDEO, LIBC, KERNEL, LIBRARIES };
#include "library_needs.h"

static const char own_needs[][12] = {ALL_OWN_FUNCTIONS};

enum {
  MOST_MODULES = 400,
  SYMBOL = 24,
  MOST_BYTES = 8 << 20,
  NEEDS = sizeof qssr_needs / sizeof *qssr_needs,
  OWN = sizeof own_needs / sizeof *own_needs,
};

static const char *const library_names[LIBRARIES] = {"/libSceAgc.sprx", "/libSceAgcDriver.sprx",
                                                     "/libSceVideoOut.sprx",
                                                     "/libSceLibcInternal.sprx", "/libkernel.sprx"};

typedef struct {
  uint64_t base, tables;
  int is_system;
} library;

int firmware_reads(const char *file) {
  for (int i = 0; i < LIBRARIES; i++) {
    size_t len = strlen(library_names[i]) - 1 - 5; /* without "/" and ".sprx" */
    if (!strncasecmp(file, library_names[i] + 1, len) && file[len] == '.')
      return 1;
  }
  return 0;
}
static int is_kernel(uint64_t p) {
  return p >> 48 == 0xffff;
}
static int kernel_read(const firmware_reader *r, uint64_t at, void *to, size_t n) {
  return is_kernel(at) && is_kernel(at + n) ? r->kernel(at, to, n) : -1;
}
static uint64_t word(const uint8_t *object, int off) {
  uint64_t v;
  memcpy(&v, object + off, 8);
  return v;
}

/* How many modules, or -1 when the list does not look like one. */
static int find_libraries(const firmware_reader *r, uint64_t process, library found[LIBRARIES]) {
  uint64_t object = 0;
  int n = 0, programs = 0;
  memset(found, 0, LIBRARIES * sizeof *found);
  if (kernel_read(r, process + PROC_LOADED, &object, 8) || kernel_read(r, object, &object, 8))
    return -1;
  for (; object && n < MOST_MODULES; n++) {
    if (n % 16 == 15 && !r->open())
      return -1;
    uint8_t o[MOD_SIZE];
    char path[128] = "";
    if (kernel_read(r, object, o, sizeof o) ||
        kernel_read(r, word(o, MOD_PATH), path, sizeof path - 1))
      return -1;
    programs += !word(o, MOD_HANDLE);
    const char *name = strrchr(path, '/');
    for (int i = 0; name && i < LIBRARIES; i++)
      if (!strcmp(name, library_names[i]) && !found[i].base)
        found[i] = (library){.base = word(o, MOD_BASE),
                             .tables = word(o, MOD_TABLES),
                             .is_system = strstr(path, "/common/lib/") != 0};
    object = word(o, MOD_NEXT);
  }
  return programs == 1 && !object ? n : -1;
}

int firmware_has_graphics(const firmware_reader *r, uint64_t process) {
  library l[LIBRARIES];
  if (find_libraries(r, process, l) <= 0)
    return -1;
  int all = 1;
  for (int i = 0; i < LIBRARIES; i++)
    all &= l[i].base != 0;
  return all ? 2 : l[GRAPHICS].base && l[DRIVER].base;
}

/* Marks the needed functions this library has, and makes a number of its list of functions and
 * where they are: the same number means the same build. 0 = the list was read. */
static int look_up(const firmware_reader *r, const library *l, int which, uint8_t *has,
                   uint64_t *init, uint64_t *build) {
  uint64_t t[TAB_COUNT];
  if (!r->open() || kernel_read(r, l->tables, t, sizeof t))
    return -1;
  uint64_t size = t[TAB_SYMBOLS_LEN], text = t[TAB_NAMES_LEN];
  if (!size || size % SYMBOL || size > MOST_BYTES || text < 12 || text > MOST_BYTES)
    return -1;
  uint8_t *symbols = malloc(size);
  char *names = malloc(text);
  int bad = !symbols || !names || kernel_read(r, t[TAB_SYMBOLS], symbols, size) || !r->open() ||
            kernel_read(r, t[TAB_NAMES], names, text);
  for (uint64_t i = 0; !bad && i < size / SYMBOL; i++) {
    uint32_t name;
    memcpy(&name, symbols + i * SYMBOL, 4);
    uint64_t value = word(symbols + i * SYMBOL, 8);
    if (!value || name + 11ull > text)
      continue;
    for (int k = 0; k < 11 + 8; k++) /* FNV-1a */
      *build =
          (*build ^ (uint8_t)(k < 11 ? names[name + k] : value >> 8 * (k - 11))) * 0x100000001b3;
    if (!memcmp(names + name, AGC_INIT, 11))
      *init = l->base + value;
    for (int k = 0; k < NEEDS; k++)
      if (qssr_needs[k].library == which && !memcmp(names + name, qssr_needs[k].name, 11))
        has[k] = 1;
    for (int k = 0; k < OWN; k++)
      if (which == KERNEL && !memcmp(names + name, own_needs[k], 11))
        has[NEEDS + k] = 1;
  }
  free(symbols);
  free(names);
  return bad ? -1 : 0;
}

typedef struct {
  uint8_t has[NEEDS + OWN];
  uint64_t init; /* sceAgcInit */
  int unread, found;
  int graphics, others; /* so many are missing, without those we have a stand-in for */
  unsigned stand_ins;
} needs;

static void find_needs(const firmware_reader *r, const library *l, needs *w, int is_short) {
  memset(w, 0, sizeof *w);
  for (int i = 0; i < LIBRARIES; i++) {
    int n = 0;
    uint64_t none = 0, build = 0xcbf29ce484222325;
    if (!l[i].base) {
      r->say("%s: not loaded", library_names[i] + 1);
      w->unread = 1;
      continue;
    }
    if (look_up(r, l + i, i, w->has, i ? &none : &w->init, &build)) {
      r->say("%s: its list can't be read", library_names[i] + 1);
      w->unread = 1;
      continue;
    }
    for (int k = 0; k < NEEDS; k++)
      n += w->has[k];
    if (!is_short || i == GRAPHICS)
      r->say("%s (%s): %d of QSSR's functions, build %016llx", library_names[i] + 1,
             l[i].is_system ? "the system's" : "the game's own", n - w->found,
             (unsigned long long)build);
    w->found = n;
  }
  for (int k = 0; k < NEEDS; k++) {
    unsigned ours = w->has[k] ? 0 : qb_stand_in(qssr_needs[k].name);
    w->stand_ins |= ours;
    if (w->has[k] || ours)
      continue;
    if (qssr_needs[k].library == GRAPHICS)
      w->graphics++;
    else
      w->others++;
  }
  for (int k = NEEDS; k < NEEDS + OWN; k++)
    w->others += !w->has[k];
}

static void say_needs(const firmware_reader *r, const needs *w) {
  int own = 0;
  r->say("functions: %d of %d", w->found, (int)NEEDS);
  char line[96] = "";
  for (int k = 0, n = 0; k < NEEDS; k++) { /* six in a line: the report has little room */
    if (!w->has[k])
      n += snprintf(line + n, sizeof line - (size_t)n, " %s", qssr_needs[k].name);
    if (n && (n >= 6 * 12 || k == NEEDS - 1)) {
      r->say("missing:%s", line);
      n = 0;
    }
  }
  if (w->stand_ins)
    r->say("ours stand in for %d of them", __builtin_popcount(w->stand_ins));
  for (int k = 0; k < OWN; k++)
    own += w->has[NEEDS + k];
  r->say("functions QSSR Bridge itself uses: %d of %d", own, (int)OWN);
  for (int k = 0; k < OWN; k++)
    if (!w->has[NEEDS + k])
      r->say("missing: %s (QSSR Bridge's)", own_needs[k]);
}

/* agc_find() can't tell an unreadable library from another one */
static const firmware_reader *source;
static int unread;
static int read_code(uint64_t at, void *to, size_t n) {
  int bad = source->game(at, to, n);
  unread |= bad != 0;
  return bad;
}

/* The start-up is not as we know it: where are the instructions agc_find() looks for? Only places
 * go into the report, none of the library's code. */
enum { LOOK_IN = 0x600, MOST_PLACES = 24, MOST_JUMPS = 3, LIBRARY_MAX = 0x100000 };
static uint32_t distance(const uint8_t *c) {
  uint32_t d;
  memcpy(&d, c, 4);
  return d;
}
static size_t read_some(const firmware_reader *r, uint64_t at, uint8_t *to, size_t n) {
  size_t got = 0;
  while (got < n) { /* the next page may not be there */
    size_t k = 0x1000 - ((at + got) & 0xfff);
    k = k < n - got ? k : n - got;
    if (r->game(at + got, to + got, k))
      break;
    got += k;
  }
  return got;
}
static void describe(const firmware_reader *r, uint64_t base, uint64_t init) {
  uint8_t c[LOOK_IN];
  uint32_t jumps[MOST_JUMPS], at = (uint32_t)(init - base);
  int n = 0;
  size_t got = read_some(r, init, c, 0x100);
  r->say("start-up at 0x%x", at);
  for (size_t i = 0; i + 5 <= got; i++) {
    uint32_t to = at + (uint32_t)i + 5 + distance(c + i + 1);
    if ((c[i] != 0xe9 && c[i] != 0xe8) || to >= LIBRARY_MAX)
      continue;
    r->say("  +0x%x %s 0x%x", (unsigned)i, c[i] == 0xe9 ? "jumps to" : "calls", to);
    if (c[i] == 0xe9 && n < MOST_JUMPS)
      jumps[n++] = to;
  }
  if (!n)
    jumps[n++] = at; /* maybe all of it is in one piece */
  for (int j = 0; j < n; j++) {
    int places = 0;
    got = read_some(r, base + jumps[j], c, sizeof c);
    r->say("function at 0x%x, 0x%x bytes read", jumps[j], (unsigned)got);
    for (size_t i = 0; i + 7 <= got && places < MOST_PLACES; i++) {
      /* every instruction that reaches a place by [rip + a 32-bit number]; the bytes say which
       * kind, for a start-up that agc_find() does not know yet */
      int len = 0, disp = 0;
      const char *what = 0;
      if (c[i] == 0x8b && (c[i + 1] & 0xc7) == 0x05)
        len = 6, disp = 2, what = "loads a dword from";
      else if (c[i] == 0x48 && c[i + 1] == 0x8b && (c[i + 2] & 0xc7) == 0x05)
        len = 7, disp = 3, what = "loads a qword from";
      else if (c[i] == 0x48 && c[i + 1] == 0x8d && (c[i + 2] & 0xc7) == 0x05)
        len = 7, disp = 3, what = "takes the address of";
      else if (c[i] == 0x80 && c[i + 1] == 0x3d)
        len = 7, disp = 2, what = "compares a byte at";
      else if (c[i] == 0x83 && c[i + 1] == 0x3d)
        len = 7, disp = 2, what = "compares a dword at";
      else if (c[i] == 0x39 && c[i + 1] == 0x3d)
        len = 6, disp = 2, what = "compares at";
      if (!what)
        continue;
      uint32_t to = jumps[j] + (uint32_t)i + (uint32_t)len + distance(c + i + disp);
      if (to >= LIBRARY_MAX)
        continue;
      places++;
      r->say("  +0x%x %s 0x%x [%02x %02x %02x]", (unsigned)i, what, to, c[i], c[i + 1], c[i + 2]);
    }
  }
}

/* The list, the functions, the graphics library's start-up. CHECK_GOOD = all could be read;
 * *start_up: 0, or what is wrong with that. */
static verdict read_all(const firmware_reader *r, uint64_t process, library l[LIBRARIES], needs *w,
                        qb_agc_places *places, const char **start_up, int is_short) {
  qb_memory code = {.read = read_code};
  int is_loaded = 1;
  source = r, unread = 0;
  memset(w, 0, sizeof *w);
  int n = r->open() ? find_libraries(r, process, l) : -1;
  if (n <= 0) {
    r->say("the list of loaded libraries: not as expected");
    return r->open() ? CHECK_UNREADABLE : CHECK_CLOSED;
  }
  if (!is_short)
    r->say("the list of loaded libraries: %d, as expected", n);
  find_needs(r, l, w, is_short);
  if (!is_short || w->graphics || w->others || w->stand_ins)
    say_needs(r, w);
  for (int i = 0; i < LIBRARIES; i++)
    is_loaded &= l[i].base != 0;
  if (!is_loaded)
    return r->open() ? CHECK_NOT_LOADED : CHECK_CLOSED;
  if (w->unread)
    return r->open() ? CHECK_UNREADABLE : CHECK_CLOSED;
  *start_up = w->init ? agc_find(&code, l[GRAPHICS].base, w->init, places) : "missing";
  if (unread) {
    r->say("the graphics library's code: can't be read");
    return r->open() ? CHECK_UNREADABLE : CHECK_CLOSED;
  }
  return CHECK_GOOD;
}

verdict firmware_check(const firmware_reader *r, uint64_t process, int *found) {
  library l[LIBRARIES];
  needs w;
  qb_agc_places places = {0};
  const char *why = 0;
  verdict v = read_all(r, process, l, &w, &places, &why, 0);
  *found = w.found;
  if (v != CHECK_GOOD)
    return v;
  r->say("the graphics library's start-up: %s", why ? "different" : "as expected");
  if (w.init && why)
    describe(r, l[GRAPHICS].base, w.init);
  else if (w.init)
    r->say("start-up at 0x%llx, version at 0x%x, code ends at 0x%x",
           (unsigned long long)(w.init - l[GRAPHICS].base), places.version, places.code_end);
  if (!r->open())
    return CHECK_CLOSED;
  int is_old = w.graphics || why;
  r->say("work for this firmware: %s",
         w.others     ? "code for the missing functions, then a test"
         : !is_old    ? "none known: QSSR may run, and we need to hear how"
         : w.graphics ? "none: its graphics library is too old, but backports bring their own"
                      : "learn this start-up (see its places above), then a test");
  if (w.others)
    return CHECK_MISSING;
  if (!is_old)
    return CHECK_GOOD;
  return l[GRAPHICS].is_system ? CHECK_OLD_GRAPHICS : CHECK_OWN_LIBRARY;
}

verdict firmware_check_game(const firmware_reader *r, uint64_t process, unsigned *stand_ins) {
  library l[LIBRARIES];
  needs w;
  qb_agc_places places = {0};
  const char *why = 0;
  verdict v = read_all(r, process, l, &w, &places, &why, 1);
  *stand_ins = 0;
  if (!r->open()) /* what was read last may be rubbish */
    return CHECK_CLOSED;
  if (v != CHECK_GOOD) /* what could not be read is not known to be missing */
    return v;
  *stand_ins = w.stand_ins;
  return w.others ? CHECK_MISSING : w.graphics || why ? CHECK_OLD_GRAPHICS : CHECK_GOOD;
}
