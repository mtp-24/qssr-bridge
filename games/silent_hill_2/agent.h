/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../agent/pssr1.h"

enum {
  /* what the plug-in changes when it is switched, and does not put back */
  SH2_DYNAMIC_RESOLUTION,
  SH2_SCREEN_PERCENTAGE,
  SH2_MIP_BIAS_LEAST,
  SH2_MIP_BIAS_MORE,
  /* what we change */
  SH2_LARGEST,
  SH2_KEPT,
  /* its own settings */
  SH2_ENABLED = SH2_KEPT,
  SH2_QUALITY,
  SH2_SETTINGS_USED,
};

typedef struct {
  pssr1_state pssr; /* must be first */
  void *settings[SH2_SETTINGS_USED];
  float kept[SH2_KEPT]; /* the game's own values while QSSR is on */
  uint32_t kept_flags[SH2_KEPT];
  float ours[SH2_KEPT]; /* and the plug-in's */
  uint32_t our_flags[SH2_KEPT];
  volatile uint32_t keeping;
  volatile uint32_t preparing; /* only the largest size is ours yet */
} sh2_state;
