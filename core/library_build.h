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
  QB_FILE_ENCRYPTED, /* still a signed and encrypted file */
  QB_FILE_MODIFIED,  /* a known build, but damaged or changed in a way we do not know */
  QB_FILE_UNKNOWN,   /* another build, or not this library at all */
} qb_file_kind;

typedef struct {
  uint8_t *file; /* QSSR_FILE_MOST bytes, the caller's */
  size_t len;
  int build; /* in QSSR_BUILD_TABLE */
} qb_library;
/* Takes the user's file as it is, signed for homebrew, marked for another SDK, or with other
 * people's code in the place of functions old firmwares lack: that is taken out again. */
qb_file_kind qb_library_open(const uint8_t *file, size_t len, qb_library *lib);
const char *qb_library_sdk(const qb_library *lib); /* "13.00" */

/* System functions that older firmwares lack, and ours for them (agent/stand_ins.c) */
enum { QB_STAND_IN_MOST = 1, QB_STAND_IN_FIND = 2, QB_STAND_IN_PRO = 4 };
/* which of these stands in for a function, by its hashed name; 0 = none does */
unsigned qb_stand_in(const char *nid);

/* Changes the opened library in place. stand_ins: those that are needed. 0 = done, else why not. */
const char *qb_library_place(qb_library *lib, const qb_image *image, const uint32_t sdk[2],
                             unsigned stand_ins);

/* Signs it for loading. Returns the size; with out == 0 only the size needed. 0 = failed. */
size_t qb_library_sign(const qb_library *lib, uint8_t *out, size_t room);
