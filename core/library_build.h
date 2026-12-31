/* Makes the copy of the user's QSSR library that one game can load.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* our code for one game, linked for QSSR's unused places (tools/build_agent.py) */
typedef struct {
  const uint8_t *text;
  size_t text_len;
  const uint8_t *rodata;
  size_t rodata_len;
} qb_image;

typedef enum {
  QB_FILE_RIGHT,
  QB_FILE_ENCRYPTED, /* still a signed or encrypted file */
  QB_FILE_MODIFIED,  /* the known build, but changed: a copy made for a mod, say */
  QB_FILE_UNKNOWN,   /* another build, or not this library at all */
} qb_file_kind;

qb_file_kind qb_library_identify(const uint8_t *file, size_t len);

/* Changes the identified file in place. 0 = done, else why not. */
const char *qb_library_place(uint8_t *file, size_t len, const qb_image *image,
                             const uint32_t sdk[2]);

/* Signs it for loading. Returns the size; with out == 0 only the size needed. 0 = failed. */
size_t qb_library_sign(const uint8_t *file, size_t len, uint8_t *out, size_t room);
