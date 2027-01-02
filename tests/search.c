/* The search for a game's places in a version nobody has added yet, in a pretend program. With a
 * marks file built in (GAME_MARKS) and a program image as argument: in the real one.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../payload/search.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef GAME_MARKS
#include GAME_MARKS
#endif

enum { LEN = 0x35123, PAGE = 0x1000, PIECE = 16 * PAGE };
static uint8_t *code;
static uint8_t data[0x2000];
static uint32_t len, unreadable = ~0u, pauses, bad;

static int read_code(uint64_t at, void *to, size_t n) {
  uint32_t off = (uint32_t)(at - 0x400000);
  if (off / PAGE != (off + n - 1) / PAGE || off + n > len)
    printf("FAIL a read across a page or past the end\n"), bad++;
  if (off / PAGE == unreadable)
    return -1;
  memcpy(to, code + off, n);
  return 0;
}
static uint32_t stop_at = ~0u;
static int go_on(void) {
  return pauses++ < stop_at;
}
static const search_reader reader = {read_code, go_on};

static int read_data(uint64_t at, void *to, size_t n) {
  memcpy(to, data + (uint32_t)(at - 0x800000), n);
  return 0;
}
static const qb_memory data_mem = {read_data, 0};

static void check(int good, const char *what) {
  bad += !good;
  printf("%s search: %s\n", good ? "ok  " : "FAIL", what);
}

/* a mark on the code at `at`; the number, if any, does not count */
static qb_mark mark(int of, uint32_t at, int n, int place, int after) {
  qb_mark m = {.of = (uint8_t)of, .key_at = (uint8_t)(n - 6), .len = (uint8_t)n};
  m.at = (int16_t)place, m.after = (int8_t)after;
  m.mask = n == 64 ? ~0ull : (1ull << n) - 1;
  if (after >= 0)
    m.mask &= ~(0xfull << place);
  m.hash = 0xcbf29ce484222325;
  for (int i = 0; i < n; i++)
    if (m.mask >> i & 1)
      m.hash = (m.hash ^ code[at + i]) * 0x100000001b3;
  memcpy(&m.key, code + at + m.key_at, 4);
  return m;
}
static void lead(uint32_t from, int after, uint32_t to) {
  int32_t d = (int32_t)(to - from - 4 - (uint32_t)after);
  memcpy(code + from, &d, 4);
}
static void rip_to(uint32_t disp_off, uint64_t target) {
  int32_t d = (int32_t)(target - (0x400000 + disp_off + 4));
  memcpy(code + disp_off, &d, 4);
}

static void pretend(void) {
  static const char *const names[] = {"a", "b", "c", "d", "e", "f", "g"};
  static const uint32_t known[7] = {1, 2, 3, 4, 5, 6, 7};
  static qb_mark marks[16];
  qb_marks all = {names, known, 7, marks, 0, 0, 0};
  qb_found f[7];
  len = LEN;
  srand(6);
  for (uint32_t i = 0; i < LEN; i++)
    code[i] = (uint8_t)(rand() >> 8);
  /* 0: at the very start and across two pieces */
  marks[all.nmarks++] = mark(0, 0, 40, 0, -1);
  marks[all.nmarks++] = mark(0, 3 * PIECE - 30, 64, 10, 0);
  /* 1: a full-length one that ends with a piece, and at the very end of the code */
  marks[all.nmarks++] = mark(1, PIECE - 64, 64, 8, 4);
  marks[all.nmarks++] = mark(1, LEN - 32, 32, 20, 1);
  marks[all.nmarks++] = mark(1, 2 * PIECE, 64, 30, 0);
  /* 2: two that say different things, 3: one that is there twice, 4: one that is gone */
  marks[all.nmarks++] = mark(2, 0x5000, 40, 10, 0);
  marks[all.nmarks++] = mark(2, 0x6000, 40, 10, 0);
  marks[all.nmarks++] = mark(2, 0x7000, 40, 10, 0);
  marks[all.nmarks++] = mark(3, 0x8000, 40, 3, -1);
  marks[all.nmarks++] = mark(4, 0x9000, 40, 3, -1);
  /* 5: in a page that can't be read; 6: numbers that lead back, and past the end of the code */
  marks[all.nmarks++] = mark(5, 0x21010, 40, 3, -1);
  marks[all.nmarks++] = mark(6, 0xa000, 40, 10, 2);
  /* then the program is linked anew: everything points elsewhere */
  lead(3 * PIECE - 20, 0, 0);
  lead(PIECE - 56, 4, 0x1234567);
  lead(LEN - 12, 1, 0x1234567);
  lead(2 * PIECE + 30, 0, 0x1234567);
  lead(0x500a, 0, 0x111111);
  lead(0x600a, 0, 0x222222);
  lead(0x700a, 0, 0x111111);
  lead(0xa00a, 2, 0x10);
  memcpy(code + 0xb000, code + 0x8000, 40);
  code[0x9005] ^= 1;
  unreadable = 0x21;
  long unread = search_code(&all, &reader, 0x400000, len, f);
  check(f[0].at == 0 && f[0].votes == 2 && !f[0].other, "the first byte, and across two pieces");
  check(f[1].at == 0x1234567 && f[1].votes == 3 && search_is_sure(&f[1]),
        "at the ends of pieces and of the code, each counted once");
  check(f[2].at == 0x111111 && f[2].votes == 2 && f[2].other == 1 && !search_is_sure(&f[2]),
        "marks that disagree are said to");
  check(!f[3].votes, "a mark that fits twice says nothing");
  check(!f[4].votes, "one changed byte is noticed");
  check(!f[5].votes && unread == 4, "a page that can't be read is counted");
  check(f[6].at == 0x10 && f[6].votes == 1 && !search_is_sure(&f[6]), "one mark is not enough");
  check(pauses == 4, "it may be stopped before each piece");
  stop_at = pauses + 2;
  check(search_code(&all, &reader, 0x400000, len, f) == -1, "stopped in the middle");
  stop_at = ~0u;
  /* two that stand in one function, behind its beginning, and one with the beginning in it */
  qb_marks far = {names, known, 1, marks + all.nmarks, 0, 0, 0};

  marks[all.nmarks] = mark(0, 0xc040, 40, -0x40, -1);
  marks[all.nmarks + 1] = mark(0, 0xc080, 40, -0x80, -1);
  marks[all.nmarks + 2] = mark(0, 0xc000, 40, 0, -1);
  far.nmarks = 2;
  search_code(&far, &reader, 0x400000, len, f);
  check(f[0].at == 0xc000 && f[0].votes == 2 && !search_is_sure(&f[0]), "never sure from afar");
  far.nmarks = 3;
  search_code(&far, &reader, 0x400000, len, f);
  check(f[0].votes == 3 && f[0].direct == 1 && search_is_sure(&f[0]), "sure with the beginning");
  marks[all.nmarks] = mark(0, 0xc000, 40, 0, -1);
  marks[all.nmarks + 1] = mark(0, 0xc014, 40, -0x14, -1);
  marks[all.nmarks + 2] = mark(0, 0xc028, 40, -0x28, -1);
  search_code(&far, &reader, 0x400000, len, f);
  check(f[0].votes == 2 && search_is_sure(&f[0]),
        "an overlapping mark does not hide a separate one");
  unreadable = ~0u;
  search_code(&all, &reader, 0x400000, len, f);
  check(f[5].votes == 1 && f[5].at == 0x21013, "a second search starts afresh");
  for (len = 0; len < 40; len++)
    search_code(&all, &reader, 0x400000, len, f);
  check(!f[1].votes, "a tiny program");
}

static void pretend_strings(void) {
  static const char *const names[] = {"s", "t"};
  static const uint32_t known[2] = {0x100000, 0x200000}; /* offsets from the program's start */
  static uint8_t text[10] = {0x74, 0, 0x65, 0, 0x73, 0, 0x74, 0, 0}; /* "test" */
  static uint8_t absent[4] = {0x61, 0, 0x62, 0};                       /* "ab", not there */
  static qb_string_mark strs[] = {{0, sizeof text, text}, {1, sizeof absent, absent}};
  qb_marks sm = {names, known, 2, 0, 0, strs, 2};
  qb_found f[2] = {0};
  memset(code, 0, 0x3000);
  memcpy(data + 0x100, text, sizeof text);
  code[0x1000] = 0x48, code[0x1001] = 0x8d, code[0x1002] = 0x35; /* lea rsi, [rip+disp] */
  rip_to(0x1003, 0x800100);
  code[0x1020] = 0x48, code[0x1021] = 0x89, code[0x1022] = 0x05; /* mov [rip+disp], rax */
  rip_to(0x1023, 0x400000 + 0x100000);
  len = PAGE + 1;
  unreadable = 1;
  check(search_code(&sm, &reader, 0x400000, len, f) == 1 &&
            search_strings(&sm, &reader, &data_mem, 0x400000, len, f) == 1,
        "an unreadable final byte counts as one KB in either scan");
  len = 0x3000;
  unreadable = ~0u;
  search_strings(&sm, &reader, &data_mem, 0x400000, len, f);
  check(f[0].at == 0x100000 && search_is_sure(&f[0]), "a setting found by its name");
  check(!f[1].votes, "a name that is not there is not a setting");

  code[0x1100] = 0x48, code[0x1101] = 0x8d, code[0x1102] = 0x35;
  rip_to(0x1103, 0x800100);
  code[0x1120] = 0x48, code[0x1121] = 0x89, code[0x1122] = 0x05;
  rip_to(0x1123, 0x400000 + 0x100000);
  memset(f, 0, sizeof f);
  search_strings(&sm, &reader, &data_mem, 0x400000, len, f);
  check(f[0].votes == 2 && search_is_sure(&f[0]), "repeated uses of a name give it one vote");
  rip_to(0x1123, 0x400000 + 0x200000);
  memset(f, 0, sizeof f);
  search_strings(&sm, &reader, &data_mem, 0x400000, len, f);
  check(f[0].other && !search_is_sure(&f[0]), "a name that leads to two places is ambiguous");

  /* a lea that crosses a piece boundary is still found */
  static const char *const bn[] = {"b"};
  static const uint32_t bk[1] = {0x300000};
  static uint8_t bt[4] = {0x62, 0, 0, 0}; /* "b" */
  static qb_string_mark bs[] = {{0, sizeof bt, bt}};
  qb_marks bm = {bn, bk, 1, 0, 0, bs, 1};
  qb_found bf[1] = {0};
  memset(code, 0, PIECE + 0x200);
  memcpy(data + 0x300, bt, sizeof bt);
  code[PIECE - 4] = 0x48, code[PIECE - 3] = 0x8d, code[PIECE - 2] = 0x35;
  rip_to(PIECE - 1, 0x800300);
  code[PIECE + 0x20] = 0x48, code[PIECE + 0x21] = 0x89, code[PIECE + 0x22] = 0x05;
  rip_to(PIECE + 0x23, 0x400000 + 0x300000);
  len = PIECE + 0x200;
  unreadable = ~0u;
  search_strings(&bm, &reader, &data_mem, 0x400000, len, bf);
  check(bf[0].at == 0x300000 && search_is_sure(&bf[0]), "a lea across a piece boundary is found");
}

int main(int n, char **arg) {
  code = calloc(1, 0x20000000);
  pretend();
  pretend_strings();
#ifdef GAME_MARKS
  static qb_found f[QB_MAX_PLACES];
  FILE *in = n > 1 ? fopen(arg[1], "rb") : 0;
  if (in) {
    int sure = 0, wrong = 0, none = 0;
    len = (uint32_t)fread(code, 1, 0x20000000, in);
    fclose(in);
    search_code(&TO_FIND, &reader, 0x400000, len, f);
    for (int i = 0; i < TO_FIND.nplaces; i++) {
      sure += search_is_sure(&f[i]);
      none += !f[i].votes;
      wrong += f[i].votes && f[i].at != TO_FIND.known[i];
    }
    printf("%d of %d sure, %d wrong, in %u KB\n", sure, TO_FIND.nplaces, wrong, len >> 10);
    check(!none && !wrong && sure > TO_FIND.nplaces * 9 / 10,
          "the version the marks were made from");
  }
#else
  (void)n, (void)arg;
#endif
  free(code);
  return bad != 0;
}
