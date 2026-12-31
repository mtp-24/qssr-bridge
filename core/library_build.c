/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "library_build.h"
#include "../build/stand_ins.h"
#include "fself.h"
#include "qssr_library.h"
#include <string.h>

#define PT_LOAD    1u
#define PT_DYNAMIC 2u
#define PT_NOTE    4u
#define PT_COMMENT 0x6fffff00u
#define PT_VERSION 0x6fffff01u
#define PF_X       1u
#define PF_R       4u
#define SIGNED_ID  0x3100000000000002ull /* the id homebrew libraries carry */

enum { PHDR_START = 0x40, PHDR_SIZE = 56, PHDRS_MOST = 32, CODE = 0, CONSTANTS = 1, COUNT_AT = 56 };

typedef struct {
  uint32_t type, flags;
  uint64_t off, vaddr, paddr, filesz, memsz, align;
} phdr;

static const qssr_build builds[QSSR_BUILDS] = QSSR_BUILD_TABLE;

/* System functions that older firmwares lack */
static const struct {
  char nid[12];
  unsigned bit;
  uint32_t slot, ours;
} stand_ins[] = {{"fxmF53LHALE", QB_STAND_IN_MOST, QSSR_SLOT_MOST, AT_stand_in_most},
                 {"3sssb+7Wn9M", QB_STAND_IN_FIND, QSSR_SLOT_FIND, AT_stand_in_find},
                 {"tU5e3f9gSiU", QB_STAND_IN_PRO, QSSR_SLOT_IS_PRO, AT_stand_in_is_pro}};
enum { STAND_INS = sizeof stand_ins / sizeof *stand_ins, JUMP = 6 };
_Static_assert(sizeof stand_in_code <= QSSR_STAND_INS_END - QSSR_STAND_INS, "must fit");

static uint32_t jump_of(const qssr_build *b, int i) {
  return i == 0 ? b->jump_most : i == 1 ? b->jump_find : b->jump_is_pro;
}

static phdr segment(const uint8_t *file, unsigned index) {
  phdr p;
  memcpy(&p, file + PHDR_START + index * PHDR_SIZE, sizeof p);
  return p;
}
static void put_segment(uint8_t *file, unsigned index, const phdr *p) {
  memcpy(file + PHDR_START + index * PHDR_SIZE, p, sizeof *p);
}
static unsigned segments(const uint8_t *file) {
  return file[COUNT_AT] | (unsigned)file[COUNT_AT + 1] << 8;
}

static int all_zero(const uint8_t *p, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (p[i])
      return 0;
  return 1;
}

/* ---- the user's file ---- */

/* The file starts as a library for the PS5 does, and as every copy we know. What it says of its
 * sections is of no use to the console and dropped. */
static int has_good_start(uint8_t *file) {
  static const uint8_t start[COUNT_AT] = {0x7f,        'E',  'L',      'F', 2,
                                          1,           1,    9,        2,   [16] = 0x18,
                                          0xfe,        0x3e, 0,        1,   [32] = PHDR_START,
                                          [52] = 0x40, 0,    PHDR_SIZE};
  enum { SECTIONS_AT = 40, SECTION_COUNTS = COUNT_AT + 2 };
  memset(file + SECTIONS_AT, 0, 8);
  memset(file + SECTION_COUNTS, 0, PHDR_START - SECTION_COUNTS);
  return !memcmp(file, start, sizeof start);
}

/* Do the headers make sense? Notes that lie outside, since the file came without them, lose their
 * length: nothing loads them. */
static int has_good_headers(qb_library *lib) {
  unsigned n = segments(lib->file);
  if (lib->len < QSSR_FILE_LEAST || lib->len > QSSR_FILE_MOST || n <= CONSTANTS || n > PHDRS_MOST ||
      !has_good_start(lib->file))
    return 0;
  for (unsigned i = 0; i < n; i++) {
    phdr p = segment(lib->file, i);
    int is_inside = p.off <= lib->len && p.filesz <= lib->len - p.off;
    int is_note = p.type == PT_NOTE || p.type == PT_COMMENT || p.type == PT_VERSION;
    if (!is_inside && !is_note)
      return 0;
    if (!is_inside) {
      p.off = p.filesz = 0;
      put_segment(lib->file, i, &p);
    }
  }
  phdr code = segment(lib->file, CODE);
  return code.type == PT_LOAD && code.flags == PF_X && !code.vaddr && code.off >= 0x1000 &&
         code.filesz == code.memsz && code.filesz <= QSSR_TEXT_ROOM &&
         code.off + QSSR_TEXT_ROOM <= lib->len;
}

/* Others have put functions of their own behind the code and changed the jumps to them. The hash
 * tells whether what is left after this is the library we know. */
static void take_out(uint8_t *code, const qssr_build *b) {
  for (int i = 0; i < STAND_INS; i++) {
    uint8_t *jump = code + jump_of(b, i);
    int32_t distance = (int32_t)(stand_ins[i].slot - (jump_of(b, i) + JUMP));
    if (jump[0] != 0xe9)
      continue;
    jump[0] = 0xff, jump[1] = 0x25;
    memcpy(jump + 2, &distance, 4);
  }
  memset(code + b->code_end, 0, QSSR_TEXT_ROOM - b->code_end);
}

/* What is hashed: each part that is loaded or read by the loader, with its header; the code with
 * zeros up to where ours begins, whatever its length; the SDK's two words as zeros. */
static int is_build(const qb_library *lib, const qssr_build *b) {
  static uint8_t all[QSSR_FILE_MOST + PHDRS_MOST * PHDR_SIZE];
  static uint8_t file[QSSR_FILE_MOST];
  uint8_t got[32];
  size_t n = 0;
  memcpy(file, lib->file, lib->len);
  memset(file + QSSR_SDK_FILE_OFF, 0, 8);
  phdr code = segment(file, CODE);
  if (code.filesz > b->code_end && file[code.off + b->jump_most] != 0xe9 &&
      file[code.off + b->jump_find] != 0xe9 && file[code.off + b->jump_is_pro] != 0xe9)
    return 0; /* more code, and nothing leads to it */
  take_out(file + code.off, b);
  code.filesz = code.memsz = QSSR_TEXT_ROOM;
  put_segment(file, CODE, &code);
  for (unsigned i = 0; i < segments(file); i++) {
    phdr p = segment(file, i);
    if (p.type == PT_NOTE || p.type == PT_COMMENT || p.type == PT_VERSION)
      continue;
    if (sizeof p > sizeof all - n)
      return 0;
    memcpy(all + n, &p, sizeof p);
    n += sizeof p;
    if (p.type != PT_LOAD && p.type != PT_DYNAMIC)
      continue;
    if (p.filesz > sizeof all - n)
      return 0;
    memcpy(all + n, file + p.off, p.filesz);
    n += p.filesz;
  }
  fself_sha256(all, n, got);
  return !memcmp(got, b->loaded_sha256, sizeof got);
}

/* What belongs to no part is never loaded: zeros, so that our code finds its room free. */
static void clear_gaps(qb_library *lib) {
  static uint8_t is_used[QSSR_FILE_MOST];
  unsigned n = segments(lib->file);
  memset(is_used, 0, sizeof is_used);
  memset(is_used, 1, PHDR_START + n * PHDR_SIZE);
  for (unsigned i = 0; i < n; i++) {
    phdr p = segment(lib->file, i);
    memset(is_used + p.off, 1, p.filesz);
  }
  for (size_t i = 0; i < lib->len; i++)
    if (!is_used[i])
      lib->file[i] = 0;
}

qb_file_kind qb_library_open(const uint8_t *file, size_t len, qb_library *lib) {
  static const uint8_t elf[4] = {0x7f, 'E', 'L', 'F'};
  lib->len = len;
  switch (fself_open(file, len, lib->file, QSSR_FILE_MOST, &lib->len)) {
  case FSELF_LOCKED:
    return QB_FILE_ENCRYPTED;
  case FSELF_BROKEN:
    return QB_FILE_UNKNOWN;
  case FSELF_OPENED:
    break;
  case FSELF_NOT_ONE:
    if (len < QSSR_FILE_LEAST || len > QSSR_FILE_MOST || memcmp(file, elf, sizeof elf))
      return QB_FILE_UNKNOWN;
    memset(lib->file, 0, QSSR_FILE_MOST);
    memcpy(lib->file, file, len);
  }
  if (!has_good_headers(lib))
    return QB_FILE_UNKNOWN;
  phdr code = segment(lib->file, CODE);
  for (int i = 0; i < QSSR_BUILDS; i++)
    if (is_build(lib, &builds[i])) {
      lib->build = i;
      take_out(lib->file + code.off, &builds[i]);
      code.filesz = code.memsz = builds[i].code_end;
      put_segment(lib->file, CODE, &code);
      clear_gaps(lib);
      return QB_FILE_RIGHT;
    }
  for (int i = 0; i < QSSR_BUILDS; i++)
    if (code.filesz >= builds[i].code_end && code.filesz < builds[i].code_end + 0x200)
      return QB_FILE_MODIFIED;
  return QB_FILE_UNKNOWN;
}
const char *qb_library_sdk(const qb_library *lib) {
  return builds[lib->build].sdk;
}

/* ---- the copy ---- */

unsigned qb_stand_in(const char *nid) {
  for (int i = 0; i < STAND_INS; i++)
    if (!strncmp(nid, stand_ins[i].nid, 11))
      return stand_ins[i].bit;
  return 0;
}

/* The library's jump to the system's function becomes one to ours. */
static const char *place_stand_ins(qb_library *lib, unsigned wanted) {
  uint8_t *code = lib->file + segment(lib->file, CODE).off;
  if (!wanted)
    return 0;
  if (!all_zero(code + QSSR_STAND_INS, QSSR_STAND_INS_END - QSSR_STAND_INS))
    return "the place for the missing functions is in use";
  memcpy(code + QSSR_STAND_INS, stand_in_code, sizeof stand_in_code);
  for (int i = 0; i < STAND_INS; i++) {
    uint32_t at = jump_of(&builds[lib->build], i);
    uint8_t *jump = code + at;
    int32_t was = (int32_t)(stand_ins[i].slot - (at + JUMP)),
            distance = (int32_t)(stand_ins[i].ours - (at + 5));
    if (!(wanted & stand_ins[i].bit))
      continue;
    if (jump[0] != 0xff || jump[1] != 0x25 || memcmp(jump + 2, &was, 4))
      return "the library's jump to a missing function is not as expected";
    jump[0] = 0xe9;
    memcpy(jump + 1, &distance, 4);
    jump[5] = 0x90;
  }
  return 0;
}

/* Puts bytes behind the end of a segment, inside the segment's last page, and makes it longer. */
static const char *append(qb_library *lib, unsigned index, uint32_t flags, uint32_t at,
                          uint32_t room_end, const uint8_t *bytes, size_t n) {
  uint8_t *file = lib->file;
  phdr p = segment(file, index);
  if (p.type != PT_LOAD || p.flags != flags || p.filesz != p.memsz)
    return "the library's segments are not as expected";
  uint64_t end = p.vaddr + p.filesz;
  if (end > at || room_end < at || n > room_end - at)
    return "our code does not fit into the library";
  uint64_t free_from = p.off + p.filesz, free_to = p.off + (room_end - p.vaddr);
  if (free_to > lib->len || !all_zero(file + free_from, free_to - free_from))
    return "the place for our code is in use";
  memcpy(file + p.off + (at - p.vaddr), bytes, n);
  p.filesz = p.memsz = at + n - p.vaddr;
  put_segment(file, index, &p);
  return 0;
}

const char *qb_library_place(qb_library *lib, const qb_image *image, const uint32_t sdk[2],
                             unsigned wanted) {
  if (!sdk[0] || !sdk[1])
    return "the game's SDK mark is not known";
  const char *why =
      append(lib, CODE, PF_X, QSSR_TEXT_ROOM, QSSR_TEXT_ROOM_END, image->text, image->text_len);
  if (!why)
    why = append(lib, CONSTANTS, PF_R, QSSR_RODATA_ROOM, QSSR_RODATA_ROOM_END, image->rodata,
                 image->rodata_len);
  if (!why)
    why = place_stand_ins(lib, wanted);
  if (why)
    return why;
  memcpy(lib->file + QSSR_SDK_FILE_OFF, sdk, 8);
  return 0;
}

size_t qb_library_sign(const qb_library *lib, uint8_t *out, size_t room) {
  return fself_make(lib->file, lib->len, SIGNED_ID, FSELF_PTYPE_FAKE, out, room);
}
