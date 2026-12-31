/* What QSSR needs and records at each pair of sizes, measured with the real library on a Mac
 * (tests/real/frames.c). A new pair must be measured the same way: never guess these.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

typedef struct {
  uint32_t out_w, out_h;       /* the picture QSSR makes */
  uint32_t in_w, in_h;         /* the largest picture it can be given */
  uint32_t context_size;       /* memory it needs, in bytes */
  uint32_t context_off;        /* where in that memory its context object starts */
  uint32_t dispatches, groups; /* what one frame's commands hold */
} qssr_size;

#define QSSR_SIGNALS 120u
#define QSSR_WAITS   114u

#define QSSR_2160P_FROM_1536P {3840, 2160, 2720, 1536, 87490560, 0x5300460, 127, 226253}
#define QSSR_2160P_FROM_1080P {3840, 2160, 1920, 1080, 46923776, 0x2c50460, 127, 114587}
#define QSSR_1440P_FROM_1440P {2560, 1440, 2560, 1440, 79233024, 0x4b20460, 126, 195417}
