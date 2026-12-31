/* fself: fake-signed SELF writer (format of ps5-payload-sdk make_fself.py).
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define FSELF_PTYPE_FAKE 1

/* Size needed when out is 0; bytes written otherwise (0 = bad ELF or out too small). */
size_t fself_make(const uint8_t *elf, size_t elf_len, uint64_t paid, uint64_t ptype, uint8_t *out,
                  size_t out_cap);

int fself_is_one(const uint8_t *file, size_t len); /* by its first bytes */
typedef enum { FSELF_OPENED, FSELF_NOT_ONE, FSELF_LOCKED, FSELF_BROKEN } fself_kind;
/* The other way round, for a file signed for homebrew: puts the ELF inside into `out`, all of whose
 * bytes are written; *out_len: how many of them are the ELF's. LOCKED: really encrypted. A version
 * note that is not there gets no length. */
fself_kind fself_open(const uint8_t *file, size_t len, uint8_t *out, size_t room, size_t *out_len);
void fself_sha256(const void *data, size_t len, uint8_t out[32]);
