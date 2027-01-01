/* Looks for a game's known places in a version nobody has added yet. Only reads, and changes
 * nothing: what it finds goes into the report, for whoever adds that version.
 * The marks are made by tools/marks.py. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>

enum { QB_MAX_PLACES = 128, QB_MAX_MARKS = 768, QB_MARK_LEN = 64 };

/* A stretch of code around one use of a place */
typedef struct {
  uint8_t of;     /* which place */
  uint32_t key;   /* four bytes to look for... */
  uint8_t key_at; /* ...and where in the stretch they are */
  uint8_t len;
  int16_t at;    /* from its start: the place itself (it may lie outside), or the 4-byte number
                    that leads to it */
  int8_t after;  /* bytes between that number and the end of its instruction; -1: no number */
  uint64_t mask; /* bit n: byte n counts */
  uint64_t hash; /* of the bytes that count: FNV-1a, 64 bits */
} qb_mark;

typedef struct {
  const char *const *names;
  const uint32_t *known; /* where they are in the version we know */
  int nplaces;
  const qb_mark *marks;
  int nmarks;
} qb_marks;

typedef struct {
  uint32_t at;    /* what most marks say; 0 = nothing was found */
  uint8_t votes;  /* how many marks say so */
  uint8_t other;  /* how many say something else */
  uint8_t direct; /* how many of the votes are from marks with the place, or a number that leads to
                     it, in them. The others only stand at some distance in the same function: they
                     are all wrong together if its beginning has changed. */
} qb_found;

typedef struct {
  int (*read)(uint64_t at, void *to, size_t n); /* the game's code; 0 = done */
  int (*go_on)(void);                           /* before each piece; 0 = stop */
} search_reader;

/* Fills found[nplaces]. Returns how many KB of the code could not be read, -1 = it was stopped. */
long search_code(const qb_marks *m, const search_reader *r, uint64_t base, uint32_t len,
                 qb_found *found);

/* All marks that fit agree, more than one did, and not only from a distance. No two marks of a
 * place overlap. */
static inline int search_is_sure(const qb_found *f) {
  return f->votes >= 2 && !f->other && f->direct;
}
