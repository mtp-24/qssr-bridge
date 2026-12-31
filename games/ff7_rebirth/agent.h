/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../agent/pssr1.h"

typedef struct {
  pssr1_state pssr; /* must be first */
  float kept;       /* the game's own smallest drawing size, in percent, while QSSR is on */
  uint32_t kept_flags;
  volatile uint32_t lowered; /* ours is in its place */
  float kept_largest;        /* the same for its largest */
  uint32_t kept_largest_flags;
  volatile uint32_t capped;
  int32_t kept_blocks; /* the same for the 2x2 blocks */
  uint32_t kept_blocks_flags;
  volatile uint32_t sharpened;
} ff7r_state;
