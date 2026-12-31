/* Walks recorded GPU commands and refuses anything not expected, before they are sent.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

typedef struct {
  const char *name; /* "QSSR", "libSceAgc" or "context" */
  uint64_t from, to;
} qb_range;

typedef struct {
  uint32_t dispatches, groups, waits, signals;
  const char *bad; /* 0: everything is as expected */
  uint32_t at;     /* the word where it was not */
} qb_commands;

void qb_check_commands(const uint32_t *words, uint32_t count, const qb_range *ranges, int nranges,
                       qb_commands *result);
