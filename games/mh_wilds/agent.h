/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../agent/pssr1.h"

int pssr1_pad_read(int handle, void *data); /* in agent/pssr1.c: behind mhw_pad_read here */

/* Who makes the picture. The RE Engine switches between the game's upscaler and PSSR, never both.
 * `wish` is what the player wants, `phase` is the current transition state. */
enum { MHW_GAME, MHW_TO_QSSR, MHW_QSSR, MHW_TO_GAME };

/* Drawing sizes (lines of 2160p), usual first; quality_wanted() in agent.c */
#define MHW_SIZES {864, 1080, 720}

typedef struct {
  pssr1_state pssr;       /* must be first */
  uint32_t main;          /* what agent/pssr1.c takes for the thread's number */
  volatile uint32_t busy; /* a thread is in here */
  volatile uint32_t wish;
  volatile uint32_t phase; /* one of the four above */
  volatile uint32_t rest;  /* controller reads until the next step */
  volatile uint32_t waited;
  volatile uint32_t restore_due; /* game's upscaler returning; restore orig_scale if 0 */
  volatile uint32_t orig_kind;   /* game's own upscaler kind saved before switching to QSSR */
  volatile uint32_t orig_on;     /* game's own asked->on byte saved before switching */
  volatile uint32_t orig_scale;  /* game's own quality index saved before switching */
  volatile uint32_t frames_then; /* QSSR's frames when it was asked for */
  volatile uint32_t interfered;  /* the game asked for another upscaler meanwhile */
  volatile uint32_t no_picture;  /* consecutive times QSSR was on and got no frame */
  volatile uint32_t gave_up;     /* gave up after too many empty tries in a row */
} mhw_state;
