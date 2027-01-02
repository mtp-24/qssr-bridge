/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../agent/pssr1.h"

#define RQ_RENDERER_DEVICE 0x20u

int pssr1_pad_read(int handle, void *data);

typedef struct {
  pssr1_state pssr;
  uint32_t busy, thread, wish, waiting_read, frame;
  uint32_t stock_kind, stock_enabled, stock_policy, stock_quality;
  uint32_t policy_mode, policy_quality;
  uint32_t phase, restore_quality;
  uintptr_t asked, used, policy;
} rq_state;
