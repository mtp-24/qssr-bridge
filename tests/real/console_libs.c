/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "console_libs.h"
#include "../../core/library_build.h"
#include "../../core/qssr_library.h"
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>
#include <unistd.h>

typedef struct {
  uint32_t type, flags;
  uint64_t off, vaddr, paddr, filesz, memsz, align;
} phdr;
typedef struct {
  uint32_t name;
  uint8_t info, other;
  uint16_t section;
  uint64_t value, size;
} symbol;
typedef struct {
  uint64_t off, info;
  int64_t add;
} relocation;
typedef struct {
  const char *name;
  uint8_t *base;
  uint64_t size, init;
  symbol *symbols;
  uint32_t nsymbols;
  const char *strings;
  relocation *relocations[2];
  uint64_t nrelocations[2];
} module;

enum { QSSR, AGC, LIBC, DRIVER, MODULES };
static module mods[MODULES];
static console *current;
uint64_t console_free_memory = 1ull << 30;
int console_missing_calls, console_submits;
const char *console_other_agc;

#define FIRST_ADDRESS 0x200000000000ull
#define WORK_AREA     0xfe0040000ull /* libSceAgc has this address built in; macOS won't map it */

static void *map(uint64_t at, uint64_t size, int protection) {
  void *p =
      mmap((void *)at, size, protection, MAP_ANON | MAP_PRIVATE | (at ? MAP_FIXED : 0), -1, 0);
  if (p == MAP_FAILED) {
    perror("mmap");
    exit(2);
  }
  return p;
}
static uint64_t next_address(uint64_t size) {
  static uint64_t next = FIRST_ADDRESS;
  uint64_t at = next;
  next += (size + 0x1ffffff) & ~0xffffffull;
  return at;
}

/* ---- system functions ---- */

static uintptr_t guard = 0x5a5a1234;
static int zero(void) {
  return 0;
}
static int is_finite(float f) {
  return isfinite(f) != 0;
}
static int chip(void) {
  return 0x740f30; /* a base console's */
}
static int guard_acquire(char *g) {
  return !*g;
}
static void guard_release(char *g) {
  *g = 1;
}
static void stack_failed(void) {
  puts("FAIL stack check");
  _exit(3);
}
static int submit(void) {
  console_submits++;
  return 0;
}
static int work_area(void **p, uint32_t *n) {
  static void *area;
  if (!area)
    area = map(next_address(0x40000), 0x40000, PROT_READ | PROT_WRITE);
  *p = area;
  *n = 0x40000;
  return 0;
}
static int map_direct(void **a, uint64_t n, int protection, int flags, int64_t off,
                      uint64_t align) {
  (void)protection, (void)flags, (void)off, (void)align;
  uint64_t at = next_address(n);
  *a = current->context_memory = map(at, (n + 0x3fff) & ~0x3fffull, PROT_READ | PROT_WRITE);
  current->context_size = n;
  return 0;
}
/* four small helpers of the driver that write markers; the real ones */
static uint32_t marker_size(uint32_t a) {
  return ((uint32_t (*)(uint32_t))(mods[DRIVER].base + 0x6d40))(a);
}
static uint32_t marker(void *a, uint32_t b, uint32_t c, void *d, uint32_t e) {
  return ((uint32_t (*)(void *, uint32_t, uint32_t, void *, uint32_t))(mods[DRIVER].base + 0x6d70))(
      a, b, c, d, e);
}
static uint32_t marker_end(void *a, uint32_t b) {
  return ((uint32_t (*)(void *, uint32_t))(mods[DRIVER].base + 0x7110))(a, b);
}
static uint32_t marker_text(void *a, uint32_t b, const void *c, uint32_t d, uint32_t e) {
  return ((uint32_t (*)(void *, uint32_t, const void *, uint32_t, uint32_t))(
      mods[DRIVER].base + 0x6fc0))(a, b, c, d, e);
}

static const struct {
  const char *nid;
  void *fn;
} functions[] = {
    {"8zTFvBIAIN8", memset},        {"Q3VBxCXhUHs", memcpy},       {"+P6FRGH4LfA", memmove},
    {"Ovb2dSJOAuE", strcmp},        {"j4ViWNHEgww", strlen},       {"6sJWiWSRuqk", strncpy},
    {"eLdDw6l0-bU", snprintf},      {"hcuQgD53UxM", printf},       {"YQ0navp+YIc", puts},
    {"wuAQt-j+p4o", exp2f},         {"Q8pvJimUWis", is_finite},    {"lYDzBVE5mZs", free},
    {"H2e8t5ScQGc", zero},          {"Ou3iL1abvng", stack_failed}, {"f7uOxY9mM1U", &guard},
    {"tU5e3f9gSiU", zero}, /* Pro? no */
    {"vSMAm3cxYTY", zero},          {"1jfXLRVzisc", zero},         {"3GPpjQdAMTw", guard_acquire},
    {"9rAeANT2tyE", guard_release}, {"cmo1RIYva9o", zero},         {"9UK1vLZQft4", zero},
    {"tn3VlD0hG60", zero},          {"0vTn5IDMU9A", chip},         {"kAPt2J4U3v8", submit},
    {"myaO-KfzonI", submit},        {"Um-jkyDy9rI", work_area},    {"ZT4ODD2Ts9o", &guard},
    {"VhLnEiTuuWo", marker_size},   {"-vc-xL+G8u0", marker},       {"LEnn-4ARRJM", marker_end},
    {"+b34-CLWc0s", marker_text},   {"L-Q3LEjIbgA", map_direct},
};

int console_allocate(uint64_t from, uint64_t to, uint64_t len, uint64_t align, int type,
                     uint64_t *at) {
  (void)from, (void)to, (void)align;
  if (type != 12 || len > console_free_memory)
    return -1;
  *at = 0x10000000;
  return 0;
}
int console_query(const void *p, uint64_t *from, uint64_t *to, uint32_t *protection) {
  *from = (uint64_t)p & ~0x3fffull;
  *to = *from + 0x4000;
  *protection = 0x33;
  return 0;
}
int console_available(uint64_t from, uint64_t to, uint64_t align, uint64_t *at, uint64_t *len) {
  (void)from, (void)to, (void)align;
  *at = 0x10000000;
  *len = console_free_memory;
  return 0;
}

/* ---- loading ---- */

static uint8_t *read_file(const char *folder, const char *name, size_t *len) {
  char path[1024];
  snprintf(path, sizeof path, "%s%s%s", folder ? folder : "", folder ? "/" : "", name);
  FILE *f = fopen(path, "rb");
  if (!f) {
    perror(path);
    exit(2);
  }
  fseek(f, 0, SEEK_END);
  *len = (size_t)ftell(f);
  rewind(f);
  uint8_t *b = malloc(*len);
  if (!b || fread(b, 1, *len, f) != *len)
    exit(2);
  fclose(f);
  return b;
}

static void take_dynamic(module *m, const uint64_t *tag, const uint64_t *end) {
  for (; tag < end && tag[0]; tag += 2)
    switch (tag[0]) {
    case 2:
      m->nrelocations[1] = tag[1] / sizeof(relocation);
      break;
    case 4:
      m->nsymbols = ((uint32_t *)(m->base + tag[1]))[1];
      break;
    case 5:
      m->strings = (char *)m->base + tag[1];
      break;
    case 6:
      m->symbols = (symbol *)(m->base + tag[1]);
      break;
    case 7:
      m->relocations[0] = (relocation *)(m->base + tag[1]);
      break;
    case 8:
      m->nrelocations[0] = tag[1] / sizeof(relocation);
      break;
    case 0xc:
      m->init = tag[1];
      break;
    case 0x17:
      m->relocations[1] = (relocation *)(m->base + tag[1]);
      break;
    }
}

/* A signed file with readable segments, as backports bring them: put the plain one together. */
static const uint8_t *plain(const uint8_t *file) {
  if (memcmp(file, "\x54\x14\xf5\xee", 4))
    return file;
  int n = *(const uint16_t *)(file + 0x18);
  const uint8_t *elf = file + 32 + 32 * n;
  const phdr *p = (const phdr *)(elf + *(const uint64_t *)(elf + 32));
  uint8_t *out = calloc(1, 4 << 20);
  memcpy(out, elf, 0x1000);
  for (int i = 0; i < n; i++) {
    uint64_t flags, off;
    memcpy(&flags, file + 32 + 32 * i, 8), memcpy(&off, file + 40 + 32 * i, 8);
    const phdr *s = &p[flags >> 20 & 0xfff];
    if (flags & 0x800)
      memcpy(out + s->off, file + off, s->filesz);
  }
  return out;
}

static void load(module *m, const char *name, const uint8_t *file) {
  file = plain(file);
  const phdr *p = (const phdr *)(file + *(const uint64_t *)(file + 32)), *dynamic = 0;
  int n = *(const uint16_t *)(file + 56);
  uint64_t end = 0;
  for (int i = 0; i < n; i++) {
    if (p[i].type == 1 && p[i].vaddr + p[i].memsz > end)
      end = p[i].vaddr + p[i].memsz;
    if (p[i].type == 2)
      dynamic = &p[i];
  }
  m->name = name;
  m->size = (end + 0x3fff) & ~0x3fffull;
  m->base = map(next_address(m->size), m->size, PROT_READ | PROT_WRITE | PROT_EXEC);
  for (int i = 0; i < n; i++)
    if (p[i].type == 1)
      memcpy(m->base + p[i].vaddr, file + p[i].off, p[i].filesz);
  const uint64_t *tags = (const uint64_t *)(file + dynamic->off);
  take_dynamic(m, tags, tags + dynamic->filesz / 8);
}

/* An import nobody provides answers 0. libSceAgc and QSSR call a few of the driver's while they
 * start; tests check that no more are called afterwards. */
static unsigned lacks; /* QB_STAND_IN_...: functions this console does not have */
static uint64_t missing(const char *nid) {
  if (lacks & qb_stand_in(nid))
    printf("FAIL %.11s was called, which this console lacks\n", nid);
  console_missing_calls++;
  if (getenv("SHOW_MISSING"))
    printf("     missing: %.11s\n", nid);
  return 0;
}
static void *stub(const char *nid) {
  static uint8_t *at;
  if (!at)
    at = map(next_address(0x10000), 0x10000, PROT_READ | PROT_WRITE | PROT_EXEC);
  uint8_t *s = at;
  at += 32;
  s[0] = 0x48, s[1] = 0xbf, memcpy(s + 2, &nid, 8); /* mov rdi, nid */
  uint64_t (*to)(const char *) = missing;
  s[10] = 0x48, s[11] = 0xb8, memcpy(s + 12, &to, 8); /* mov rax, missing */
  s[20] = 0xff, s[21] = 0xe0;                         /* jmp rax */
  return s;
}

/* QSSR uses four routines of the console's own C library */
static int from_libc(const module *user, const char *nid) {
  static const char *const names[] = {"rDMyAf1Jhug", "fxmF53LHALE", "3BytPOQgVKc", "3sssb+7Wn9M"};
  for (int i = 0; user == &mods[QSSR] && i < 4; i++)
    if (!strncmp(nid, names[i], 11))
      return 1;
  return 0;
}
static void *find(const module *user, const char *nid) {
  if (user == &mods[QSSR] && lacks & qb_stand_in(nid))
    return stub(strdup(nid)); /* its import names are wiped later */
  for (size_t i = 0; i < sizeof functions / sizeof *functions; i++)
    if (!strncmp(nid, functions[i].nid, 11))
      return functions[i].fn;
  for (int k = 0; k < DRIVER; k++) {
    if (k == LIBC && !from_libc(user, nid))
      continue;
    for (uint32_t i = 0; i < mods[k].nsymbols; i++)
      if (mods[k].symbols[i].section &&
          !strncmp(mods[k].strings + mods[k].symbols[i].name, nid, 11))
        return mods[k].base + mods[k].symbols[i].value;
  }
  return stub(nid);
}
static void relocate(module *m) {
  for (int k = 0; k < 2; k++)
    for (uint64_t i = 0; i < m->nrelocations[k]; i++) {
      const relocation *r = &m->relocations[k][i];
      uint32_t type = (uint32_t)r->info;
      uint64_t value;
      if (type == 8) {
        value = (uint64_t)m->base + (uint64_t)r->add;
      } else if (type == 1 || type == 6 || type == 7) {
        const symbol *s = &m->symbols[r->info >> 32];
        value = (uint64_t)(s->section ? m->base + s->value : find(m, m->strings + s->name));
        value += type == 1 ? (uint64_t)r->add : 0;
      } else {
        continue;
      }
      memcpy(m->base + r->off, &value, 8);
    }
}

/* libSceAgc's work area has a fixed address on the console: point its code at ours */
static void move_work_area(void) {
  void *area;
  uint32_t n;
  work_area(&area, &n);
  for (uint64_t i = 0; i < 0x17000; i++) {
    uint64_t w;
    memcpy(&w, mods[AGC].base + i, 8);
    if (w < WORK_AREA || w >= WORK_AREA + 0x100)
      continue;
    w += (uint64_t)area - WORK_AREA;
    memcpy(mods[AGC].base + i, &w, 8);
    i += 7;
  }
}

static void fault(int sig, siginfo_t *info, void *context) {
  uint64_t ip = ((ucontext_t *)context)->uc_mcontext->__ss.__rip;
  printf("FAIL signal %d at address %p, code at %llx\n", sig, info->si_addr, ip);
  for (int i = 0; i < MODULES; i++)
    if (mods[i].base && ip - (uint64_t)mods[i].base < mods[i].size)
      printf("     in %s + 0x%llx\n", mods[i].name, ip - (uint64_t)mods[i].base);
  fflush(stdout);
  _exit(4);
}

static void open_all(console *c, const char *folder, const uint8_t *qssr) {
  struct sigaction sa = {.sa_sigaction = fault, .sa_flags = SA_SIGINFO};
  size_t n;
  sigaction(SIGSEGV, &sa, 0);
  sigaction(SIGBUS, &sa, 0);
  sigaction(SIGILL, &sa, 0);
  setvbuf(stdout, 0, _IOLBF, 0); /* what was said must survive _exit */
  memset(c, 0, sizeof *c);
  current = c;
  lacks = getenv("LACKS") ? (unsigned)atoi(getenv("LACKS")) : 0;
  load(&mods[QSSR], "QSSR", qssr);
  load(&mods[AGC], "libSceAgc",
       console_other_agc ? read_file(0, console_other_agc, &n)
                         : read_file(folder, "libSceAgc.sprx", &n));
  load(&mods[LIBC], "libSceLibcInternal", read_file(folder, "libSceLibcInternal.sprx", &n));
  load(&mods[DRIVER], "libSceAgcDriver", read_file(folder, "libSceAgcDriver.sprx", &n));
  relocate(&mods[DRIVER]);
  relocate(&mods[QSSR]);
  relocate(&mods[AGC]);
  relocate(&mods[LIBC]);
  /* The file's import names were loaded behind QSSR's data; the console keeps them elsewhere, and
   * both working payloads found the rest of that page empty. */
  memset(mods[QSSR].base + QSSR_END, 0, QSSR_STATE + QSSR_STATE_ROOM - QSSR_END);
  move_work_area();
  static uint32_t game_state;
  ((int (*)(uint64_t, void *, void *))(mods[AGC].base + mods[AGC].init))(0, 0, 0);
  ((int (*)(uint64_t, void *, void *))(mods[QSSR].base + mods[QSSR].init))(0, 0, 0);
  c->agc_init = (uint64_t)find(&mods[AGC], "23LRUSvYu1M");
  c->agc_size = mods[AGC].size;
  if (((int (*)(void *, int))c->agc_init)(&game_state, 13))
    puts("FAIL the game's sceAgcInit"), exit(3);
  console_missing_calls = console_submits = 0; /* what starting libSceAgc does is not our concern */
  c->qssr = mods[QSSR].base;
  c->agc = mods[AGC].base;
  c->direct_memory = 0x300000000ull;
}

void console_open(console *c, const char *folder, const agent_code *a) {
  size_t n;
  const char *other = getenv("QSSR_FILE"), *ours = getenv("STAND_INS");
  uint8_t *file = other ? read_file(0, other, &n) : read_file(folder, "libScePsmlMfsr2b.prx", &n);
  qb_library lib = {.file = malloc(QSSR_FILE_MOST)};
  if (qb_library_open(file, n, &lib) != QB_FILE_RIGHT)
    puts("FAIL this is not QSSR's library"), exit(3);
  uint8_t *qssr = lib.file;
  if (a) {
    static const uint32_t sdk[2] = {0x11590001, 0x09000040};
    qb_image image = {a->text, a->text_len, a->rodata, a->rodata_len};
    const char *why = qb_library_place(&lib, &image, sdk, ours ? (unsigned)atoi(ours) : 0);
    if (why)
      printf("FAIL %s\n", why), exit(3);
  }
  open_all(c, folder, qssr);
}
void console_open_file(console *c, const char *folder, const char *path) {
  size_t n;
  open_all(c, folder, read_file(0, path, &n));
}

void console_image(uint32_t d[8], uint64_t at, uint32_t w, uint32_t h, uint32_t format) {
  memset(d, 0, 32);
  w--, h--;
  d[0] = (uint32_t)(at >> 8);
  d[1] = (uint32_t)(at >> 40 & 0xff) | format << 20 | (w & 3) << 30;
  d[2] = w >> 2 | h << 14 | 1u << 31;
  d[3] = 4 | 5 << 3 | 6 << 6 | 7 << 9 | 9u << 28;
}
