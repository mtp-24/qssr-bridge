/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "library_build.h"
#include "fself.h"
#include "qssr_library.h"
#include <string.h>

#define PT_LOAD    1u
#define PF_X       1u
#define PF_R       4u
#define SIGNED_ID  0x3100000000000002ull /* the id homebrew libraries carry */
#define PHDR_START 0x40u
#define PHDR_SIZE  56u

typedef struct {
  uint32_t type, flags;
  uint64_t off, vaddr, paddr, filesz, memsz, align;
} phdr;

static phdr segment(const uint8_t *file, unsigned index) {
  phdr p;
  memcpy(&p, file + PHDR_START + index * PHDR_SIZE, sizeof p);
  return p;
}

static int all_zero(const uint8_t *p, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (p[i])
      return 0;
  return 1;
}

qb_file_kind qb_library_identify(const uint8_t *file, size_t len) {
  static const uint8_t want[32] = QSSR_FILE_SHA256;
  static const uint8_t self_magic[2][4] = {{0x4f, 0x15, 0x3d, 0x1d}, {0x54, 0x14, 0xf5, 0xee}};
  uint8_t got[32];
  if (len >= 4 && (!memcmp(file, self_magic[0], 4) || !memcmp(file, self_magic[1], 4)))
    return QB_FILE_ENCRYPTED;
  if (len != QSSR_FILE_SIZE)
    return QB_FILE_UNKNOWN;
  fself_sha256(file, len, got);
  if (!memcmp(got, want, sizeof got))
    return QB_FILE_RIGHT;
  return memcmp(file,
                "\x7f"
                "ELF",
                4)
             ? QB_FILE_UNKNOWN
             : QB_FILE_MODIFIED;
}

/* Puts bytes behind the end of a segment, inside the segment's last page, and makes it longer. */
static const char *append(uint8_t *file, size_t len, unsigned index, uint32_t flags, uint32_t at,
                          uint32_t room_end, const uint8_t *bytes, size_t n) {
  phdr p = segment(file, index);
  if (p.type != PT_LOAD || p.flags != flags || p.filesz != p.memsz)
    return "the library's segments are not as expected";
  uint64_t end = p.vaddr + p.filesz;
  if (end > at || room_end < at || n > room_end - at)
    return "our code does not fit into the library";
  uint64_t free_from = p.off + p.filesz, free_to = p.off + (room_end - p.vaddr);
  if (free_to > len || !all_zero(file + free_from, free_to - free_from))
    return "the place for our code is in use";
  memcpy(file + p.off + (at - p.vaddr), bytes, n);
  p.filesz = p.memsz = at + n - p.vaddr;
  memcpy(file + PHDR_START + index * PHDR_SIZE, &p, sizeof p);
  return 0;
}

const char *qb_library_place(uint8_t *file, size_t len, const qb_image *image,
                             const uint32_t sdk[2]) {
  uint32_t mark[2];
  if (len != QSSR_FILE_SIZE)
    return "not the expected library";
  memcpy(mark, file + QSSR_SDK_FILE_OFF, sizeof mark);
  if (mark[0] != QSSR_SDK_WORD0 || mark[1] != QSSR_SDK_WORD1)
    return "the library's SDK mark is not as expected";
  if (!sdk[0] || !sdk[1])
    return "the game's SDK mark is not known";
  const char *why =
      append(file, len, 0, PF_X, QSSR_TEXT_ROOM, QSSR_TEXT_ROOM_END, image->text, image->text_len);
  if (!why)
    why = append(file, len, 1, PF_R, QSSR_RODATA_ROOM, QSSR_RODATA_ROOM_END, image->rodata,
                 image->rodata_len);
  if (why)
    return why;
  memcpy(file + QSSR_SDK_FILE_OFF, sdk, sizeof mark);
  return 0;
}

size_t qb_library_sign(const uint8_t *file, size_t len, uint8_t *out, size_t room) {
  return fself_make(file, len, SIGNED_ID, FSELF_PTYPE_FAKE, out, room);
}
