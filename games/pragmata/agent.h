/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../agent/pssr1.h"

int pssr1_pad_read(int handle, void *data); /* in agent/pssr1.c: behind one of our own here */

/* Who makes the picture. The engine itself changes between the two, and never has both. `wish` is
 * what the user wants, `phase` what happens; `now` in agent/pssr1.c only follows `wish`. */
enum { PG_GAME, PG_TO_QSSR, PG_QSSR, PG_TO_GAME };

/* the player's choice of lines drawn, the usual one first; quality_wanted() in agent.c */
#define PG_SIZES {864, 1080, 720}

typedef struct {
  pssr1_state pssr;       /* must be first */
  uint32_t main;          /* what agent/pssr1.c takes for the thread's number */
  volatile uint32_t busy; /* a thread is in here */
  volatile uint32_t wish;
  volatile uint32_t phase; /* one of the four above */
  volatile uint32_t rest;  /* controller reads until its next step */
  volatile uint32_t waited;
  volatile uint32_t fsr1_due;    /* FSR 1 comes back after us, and has no quality yet */
  volatile uint32_t frames_then; /* QSSR's frames when it was asked for */
  volatile uint32_t interfered;  /* the game asked for another upscaler meanwhile */
  volatile uint32_t no_picture;  /* so many times in a row QSSR was on and got none */
  volatile uint32_t gave_up;     /* so many times that was too often, and QSSR went off */
} pg_state;
