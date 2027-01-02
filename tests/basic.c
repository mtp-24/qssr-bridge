/* What can be checked without any Sony file, on any computer.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../agent/command_check.h"
#include "../core/fself.h"
#include "../core/library_build.h"
#include "../core/qssr_library.h"
#include "../payload/agc.h"
#include "../payload/hooks.h"
#include "../payload/log.h"
#include "../payload/marker.h"
#include "../payload/memory.h"
#include "../payload/program.h"
#include "../payload/settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int bad;
static void check(int good, const char *what) {
  printf("%s %s\n", good ? "ok  " : "FAIL", what);
  bad |= !good;
}
void say(const char *f, ...) {
  (void)f;
}
void log_note(const char *f, ...) {
  (void)f;
}
const char *log_note_line(int back) {
  (void)back;
  return 0;
}
void log_note_reset(void) {
}

/* ---- memory ---- */

static uint64_t words[8];
static int silent, broken_write;
static int plain_read(uint64_t at, void *to, size_t n) {
  if (!silent)
    memcpy(to, (void *)(uintptr_t)at, n);
  return 0;
}
static int plain_write(uint64_t at, const void *from, size_t n) {
  if (broken_write && at == (uint64_t)(uintptr_t)&words[broken_write])
    return 0; /* says it did */
  memcpy((void *)(uintptr_t)at, from, n);
  return 0;
}
static const qb_memory plain = {plain_read, plain_write};

static void memory(void) {
  uint64_t v = 5, at = (uint64_t)(uintptr_t)&words[1];
  check(!write_surely(&plain, at, &v, 8) && words[1] == 5, "a write arrives");
  broken_write = 1, v = 6;
  check(write_surely(&plain, at, &v, 8), "a write that does nothing is noticed");
  broken_write = 0, silent = 1;
  check(read_surely(&plain, at, &v, 8), "a read that does nothing is noticed");
  silent = 0;
}

/* ---- hooks ---- */

static void hooks(void) {
  static const qb_hook h[] = {{.name = "a", .off = 0, .agent_off = 1},
                              {.name = "b", .off = 8, .agent_off = 2},
                              {.name = "pad", .off = 16, .agent_off = 3}};
  const qb_game g = {.hooks = h, .nhooks = 3};
  const uint64_t stock[] = {10, 20, 30}, real[] = {11, 20, 30}, library = 1000;
  const qb_place p = {.data = &plain, .base = (uint64_t)(uintptr_t)words};
  int left;
  memcpy(words, stock, sizeof stock);
  check(!hooks_check(&g, &p, stock), "untouched places are accepted");
  words[1] = 21;
  check(hooks_check(&g, &p, stock) != 0, "a changed place is refused");
  words[1] = 20;
  check(!hooks_install(&g, &p, stock, library, &left) && words[0] == 1001 && words[1] == 1002 &&
            words[2] == 1003,
        "all go in");
  words[0] = 10, words[2] = 77;
  check(!hooks_look_after(&g, &p, stock, real, library) && words[0] == 1001 && words[2] == 77,
        "one taken out by the system is back; another mod on the controller is left alone");
  words[0] = 11;
  check(!hooks_look_after(&g, &p, stock, real, library) && words[0] == 1001,
        "one the system links late is taken back too");
  words[0] = 99;
  int r = 0;
  for (int i = 0; i < 5; i++)
    r = hooks_look_after(&g, &p, stock, real, library);
  check(r && words[0] == 99, "something unknown elsewhere is reported, not overwritten");
  memcpy(words, stock, sizeof stock);
  hooks_install(&g, &p, stock, library, &left);
  words[0] = 99;
  check(!hooks_look_after(&g, &p, stock, real, library), "and counted anew in the next game");
  memcpy(words, stock, sizeof stock);
  broken_write = 1;
  check(hooks_install(&g, &p, stock, library, &left) && !left &&
            !memcmp(words, stock, sizeof stock),
        "when one can't be changed, all are put back");
  broken_write = 0;
}

/* ---- facts read from the program ---- */

static void program(void) {
  static uint8_t p[0x30000];
  const uint64_t base = (uint64_t)(uintptr_t)p;
  const qb_place place = {.data = &plain, .code = &plain, .base = base};
  const qb_hook h = {.name = "x", .off = 0x1000},
                pro = {.name = "y", .off = 0x1000, .may_answer_0 = 1};
  uint64_t v = 0x1234567, stock;
  memcpy(p + 0x1000, &v, 8);
  check(program_import(&place, &h, v, &stock) == IMPORT_LINKED && stock == v, "a linked import");
  check(program_import(&place, &h, v + 1, &stock) == IMPORT_ODD, "another mod's function");
  int32_t to = 0x1000 - 0x806;
  p[0x800] = 0xff, p[0x801] = 0x25, memcpy(p + 0x802, &to, 4);
  v = base + 0x806, memcpy(p + 0x1000, &v, 8);
  check(program_import(&place, &h, 0, &stock) == IMPORT_NOT_LINKED && stock == v,
        "an import nobody has called yet");
  to++, memcpy(p + 0x802, &to, 4);
  check(program_import(&place, &h, 0, &stock) == IMPORT_ODD, "a stub of another import");
  v = base + 0x900, memcpy(p + 0x1000, &v, 8), memcpy(p + 0x900, "\x31\xc0\xc3", 3);
  check(program_import(&place, &pro, 5, &stock) == IMPORT_BACKPORT && stock == v,
        "a backport's \"return 0\"");
  check(program_import(&place, &h, 5, &stock) == IMPORT_ODD, "is refused where it is not expected");
  memcpy(p + 0x900, "\x55\x48\x89\xe5", 4); /* not a "return 0" any more */
  check(program_import(&place, &pro, 5, &stock) == IMPORT_BACKPORT && stock == v,
        "a backport's own function is taken where it is allowed");
  check(program_import(&place, &h, 5, &stock) == IMPORT_ODD, "and refused where it is not");

  uint32_t sdk[2];
  check(program_sdk(&place, 0x1000, sdk) != 0, "no SDK words, none invented");
  static const uint32_t words2[] = {0x60, 0, 0x4942524f, 5, 0x11590001, 0x09000040};
  memcpy(p + 0x11f8, words2, sizeof words2); /* across two pieces of the search */
  check(!program_sdk(&place, 0x1000, sdk) && sdk[0] == 0x11590001 && sdk[1] == 0x09000040,
        "the SDK words are found");
}

/* ---- the graphics library ---- */

static void older_graphics_library(void) {
  static uint8_t l[0x60000];
  const uint64_t base = (uint64_t)(uintptr_t)l, init = base + 0x9000;
  const uint32_t at = 0x8000;
  qb_agc_places p;
  struct {
    uint32_t off, len, to;
    const char *head, *tail;
  } c[] = {{0x85, 6, 0x46004, "\x8b\x05", ""},
           {0x94, 6, 0x46054, "\x8b\x0d", ""},
           {0xbdc, 7, 0x460c0, "\x80\x3d", "\x00\x0f\x84"},
           {0xbf0, 7, 0x34011, "\x80\x3d", "\x00\x74\x9a"}};
  int32_t to = (int32_t)(at - 0x9051);
  l[0x904c] = 0xe9, memcpy(l + 0x904d, &to, 4);
  for (int i = 0; i < 4; i++) {
    to = (int32_t)(c[i].to - (at + c[i].off + c[i].len));
    memcpy(l + at + c[i].off, c[i].head, 2);
    memcpy(l + at + c[i].off + 2, &to, 4);
    memcpy(l + at + c[i].off + 6, c[i].tail, i < 2 ? 0 : 3);
  }
  check(!agc_find(&plain, base, init, &p) && p.version == 0x46004 && p.second == 0x46054 &&
            p.ready == 0x460c0 && p.fresh == 0x34011 && p.list == 0x460e8 && p.code_end == 0x34000,
        "the places of the one that some backports bring, too");
  l[at + 0xbdc + 2] ^= 4;
  check(agc_find(&plain, base, init, &p) != 0, "there, too, one place elsewhere: refused");
}

static void graphics_library(void) {
  static uint8_t l[0x60000];
  const uint64_t base = (uint64_t)(uintptr_t)l, init = base + 0x9000;
  const uint32_t at = 0x8000;
  qb_agc_places p;
  struct {
    uint32_t off, len, to;
    const char *head, *tail;
  } c[] = {{0x89, 6, 0x45fe4, "\x8b\x05", ""},
           {0x9f, 6, 0x46034, "\x8b\x0d", ""},
           {0x4cd, 7, 0x460a0, "\x80\x3d", "\x00\x0f\x84"},
           {0x4e5, 7, 0x34011, "\x80\x3d", "\x00\x0f\x84"}};
  int32_t to = (int32_t)(at - 0x905b);
  l[0x9056] = 0xe9, memcpy(l + 0x9057, &to, 4);
  for (int i = 0; i < 4; i++) {
    to = (int32_t)(c[i].to - (at + c[i].off + c[i].len));
    memcpy(l + at + c[i].off, c[i].head, 2);
    memcpy(l + at + c[i].off + 2, &to, 4);
    memcpy(l + at + c[i].off + 6, c[i].tail, i < 2 ? 0 : 3);
  }
  check(!agc_find(&plain, base, init, &p) && p.version == 0x45fe4 && p.second == 0x46034 &&
            p.ready == 0x460a0 && p.fresh == 0x34011 && p.list == 0x460c8 && p.code_end == 0x34000,
        "the graphics library's places are found");
  memcpy(l + at + 0x4e5 + 6, "\x01\x0f\x85", 3);
  check(!agc_find(&plain, base, init, &p) && p.fresh == 0x34011, "also when it asks the other way");
  l[at + 0x4cd + 2] ^= 4;
  check(agc_find(&plain, base, init, &p) != 0, "one place elsewhere: refused");
  l[at + 0x4cd + 2] ^= 4, l[at + 0x89] = 0x90;
  check(agc_find(&plain, base, init, &p) != 0, "other code: refused");
  check(agc_find(&plain, base, 0, &p) != 0, "no sceAgcInit: refused");
  older_graphics_library();
}

/* ---- run marker ---- */

static void markers(void) {
  check(marker_judge("a1 G", 0xa1) == MARKER_THIS_BOOT, "a bad end, this start of the console");
  check(marker_judge("a1 G", 0xb2) == MARKER_OLD, "a bad end before a restart");
  check(marker_judge("", 0xb2) == MARKER_THIS_BOOT, "unreadable: the careful answer");
  check(marker_judge("a1 G", 0) == MARKER_THIS_BOOT, "no kernel address: the careful answer");
}

/* ---- the user's file ---- */

/* A small ELF: signed and opened again it is the same, and nothing damaged gets through or out of
 * its room. */
static void signed_files(void) {
  enum { LEN = 0x4300, NOTE = 0x4200 };
  uint8_t elf[LEN] = "\x7f"
                     "ELF",
          signed_[0x9000], back[LEN], small[0x100];
  size_t m;
  elf[0x20] = 64, elf[0x34] = 64, elf[0x36] = 56, elf[0x38] = 2;
  const uint64_t parts[2][7] = {{1ull | 5ull << 32, 0x100, 0, 0, 0x4100, 0x4100, 0x4000},
                                {0x6fffff01u, NOTE, 0, 0, 0x20, 0, 16}};
  memcpy(elf + 64, parts, sizeof parts);
  for (int i = 0x100; i < NOTE + 0x20; i++)
    elf[i] = (uint8_t)(i * 7 + (i >> 8));
  size_t n = fself_make(elf, LEN, 1, 1, signed_, sizeof signed_);
  check(n && fself_open(signed_, n, back, LEN, &m) == FSELF_OPENED && m == NOTE + 0x20 &&
            !memcmp(back, elf, LEN),
        "a signed file opens to what it was");
  check(fself_open(signed_, n - 0x20, back, LEN, &m) == FSELF_OPENED && !back[64 + 56 + 32] &&
            !memcmp(back + 0x100, elf + 0x100, 0x4100),
        "also without its version note");
  check(fself_open(signed_, n, small, sizeof small, &m) == FSELF_BROKEN,
        "not into too little room");
  signed_[32 + 32] |= 2;
  check(fself_open(signed_, n, back, LEN, &m) == FSELF_LOCKED, "an encrypted part is noticed");
  signed_[32 + 32] ^= 2;
  int good = 1;
  for (size_t cut = 0; cut < n; cut += cut < 0x400 ? 1 : 97) { /* the sanitizer watches */
    uint8_t *piece = malloc(cut ? cut : 1);
    memcpy(piece, signed_, cut);
    fself_kind k = fself_open(piece, cut, back, LEN, &m);
    good &= k != FSELF_OPENED || !memcmp(back + 0x100, elf + 0x100, 0x4100);
    free(piece);
  }
  for (size_t at = 4; at < 0x200; at++)
    for (int bit = 0; bit < 8; bit++) {
      signed_[at] ^= 1 << bit;
      fself_open(signed_, n, back, LEN, &m);
      signed_[at] ^= 1 << bit;
    }
  check(good, "a cut or damaged one is never taken for whole");
}

static void library(void) {
  uint8_t *f = calloc(1, QSSR_FILE_MOST);
  qb_library lib = {.file = malloc(QSSR_FILE_MOST)};
  static const uint32_t sdk[2] = {1, 2};
  static const uint8_t code[4] = {1, 2, 3, 4};
  const qb_image image = {code, 4, code, 4};
  const uint64_t part[7] = {1 | 1ull << 32, 0x4000, 0, 0, 0x2d3ae, 0x2d3ae, 0x4000};
  check(qb_library_open(f, 0, &lib) == QB_FILE_UNKNOWN, "an empty file is unknown");
  check(qb_library_open(f, QSSR_FILE_MOST, &lib) == QB_FILE_UNKNOWN, "a file of zeros is unknown");
  memcpy(f, "\x54\x14\xf5\xee", 4);
  check(qb_library_open(f, 100, &lib) == QB_FILE_ENCRYPTED, "an encrypted file is named so");
  static const uint8_t start[56] = {0x7f,        'E',  'L',  'F', 2, 1,         1,         9, 2,
                                    [16] = 0x18, 0xfe, 0x3e, 0,   1, [32] = 64, [52] = 64, 0, 56};
  memcpy(f, start, sizeof start);
  check(qb_library_open(f, QSSR_FILE_MOST, &lib) == QB_FILE_UNKNOWN, "another library is unknown");
  f[56] = 14;
  memcpy(f + 64, part, sizeof part);
  check(qb_library_open(f, QSSR_FILE_MOST, &lib) == QB_FILE_MODIFIED, "a changed one is named so");
  f[32] = 0;
  check(qb_library_open(f, QSSR_FILE_MOST, &lib) == QB_FILE_UNKNOWN, "a damaged header");
  f[32] = 64;
  /* parts that together are longer than any file: nothing may be written past the buffers */
  const uint64_t big[2][7] = {{1, 0, 0, 0, QSSR_FILE_MOST - 0x2d400 - 112},
                              {1, 0, 0, 0, QSSR_FILE_MOST}};
  memcpy(f + 64 + 56, big, sizeof big);
  check(qb_library_open(f, QSSR_FILE_MOST, &lib) != QB_FILE_RIGHT, "nor one with endless parts");
  memset(f + 64 + 56, 0, sizeof big);
  check(qb_library_open(f, QSSR_FILE_MOST + 1, &lib) == QB_FILE_UNKNOWN, "one too long is refused");
  check(qb_library_place(&lib, &image, sdk, 7) != 0, "and nothing is put into it");
  check(qb_stand_in("3sssb+7Wn9M") == QB_STAND_IN_FIND && !qb_stand_in("23LRUSvYu1M"),
        "we stand in for what we have");
  signed_files();
  free(f);
  free(lib.file);
}

/* ---- the checker of GPU commands ---- */

static void commands(void) {
  uint32_t w[64];
  qb_range allowed = {"ours", 0x100000, 0x200000};
  qb_commands c;
  for (int i = 0; i < 64; i++)
    w[i] = 0xffff1000; /* filler of one word */
  qb_check_commands(w, 64, &allowed, 1, &c);
  check(!c.bad && !c.dispatches, "fillers are fine");
  w[5] = 0xc0ffee00;
  qb_check_commands(w, 64, &allowed, 1, &c);
  check(c.bad != 0, "an unknown command is refused");
}

static void settings(void) {
  char t[256] = "";
  qb_settings s = settings_find(t, "PPSA1");
  check(s.on == -1 && s.sharpness == -1 && s.size == -1, "settings: nothing chosen yet");
  check(!settings_put(t, sizeof t, "PPSA1", "One", (qb_settings){1, 3, 900, -1}),
        "settings: the first game");
  check(!settings_put(t, sizeof t, "PPSA12", "One Two", (qb_settings){-1, 10, -1, -1}), "a second");
  check(!settings_put(t, sizeof t, "PPSA1", "One", (qb_settings){0, 0, 720, -1}),
        "the first again");
  check(!strcmp(t, "PPSA1 qssr=off sharpness=0 size=720 One\nPPSA12 sharpness=100 One Two\n"),
        "its text");
  s = settings_find(t, "PPSA12");
  check(s.on == -1 && s.sharpness == 10, "settings: only what was chosen");
  s = settings_find(t, "PPSA1");
  check(s.on == 0 && s.sharpness == 0 && s.size == 720, "settings: off and none are choices");
  strcpy(t,
         "# mine\r\nPPSA1 qssr=on sharpness=45\r\nPPSA2 sharpness=900 qssr=maybe size=-3\nPPSA3");
  s = settings_find(t, "PPSA1");
  check(s.on == 1 && s.sharpness == 4, "settings: written by hand");
  s = settings_find(t, "PPSA2");
  check(s.on == -1 && s.sharpness == -1 && s.size == -1, "settings: nonsense counts as not chosen");
  check(!settings_put(t, sizeof t, "PPSA4", "Four", (qb_settings){1, -1, -1, -1}) &&
            strstr(t, "PPSA3\nPPSA4 qssr=on Four\n") && !strncmp(t, "# mine\r\n", 8),
        "settings: other lines stay");
  char small[40] = "PPSA1 qssr=on One\n";
  check(settings_put(small, sizeof small, "PPSA2", "A long name", (qb_settings){1, 5, -1, -1}) &&
            !strcmp(small, "PPSA1 qssr=on One\n"),
        "settings: no room, nothing changed");
}

/* a file that can't be read when the game starts, but later: nothing in it is lost */
static void settings_on_disk(void) {
  static const char file[] = QB_FOLDER "/settings.txt";
  unlink(file);
  check(!settings_save("PPSA1", "One", (qb_settings){-1, -1, -1, 0}) &&
            settings_load("PPSA1").buttons == 0,
        "settings: no buttons");
  check(!settings_save("PPSA1", "One", (qb_settings){0, 4, 900, -1}), "settings: saved");
  chmod(file, 0);
  qb_settings s = settings_load("PPSA1");
  check(s.on == -1 && s.sharpness == -1 && s.size == -1, "settings: a closed file");
  s.sharpness = 7;
  check(settings_save("PPSA1", "One", s), "settings: which can't be saved to");
  chmod(file, 0600);
  check(!settings_save("PPSA1", "One", s), "settings: open again");
  s = settings_load("PPSA1");
  check(s.on == 0 && s.sharpness == 7 && s.size == 900 && s.buttons == 0,
        "settings: and nothing is lost");
  unlink(file);
}

int main(void) {
  memory();
  hooks();
  program();
  graphics_library();
  markers();
  library();
  commands();
  settings();
  settings_on_disk();
  puts(bad ? "FAILED" : "all passed");
  return bad;
}
