/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../agent/pssr1.h"

/* in agent/pssr1.c: behind functions of our own here */
int pssr1_packet_size(void *context, uint32_t *words);
int pssr1_dispatch(void *context, const void *packet, const void *parameters);
int pssr1_pad_read(int handle, void *data);
int stellar_set(void *setting, const uint16_t *text, uint32_t by, uint64_t tag);

/* The game's settings that change while QSSR draws */
enum {
  SB_KEEP_SIZE,
  SB_KEEP_SMALLEST,
  SB_KEEP_LARGEST,
  SB_KEEP_SIZES, /* those are ours; the plug-in sets the rest */
  SB_KEEP_SAMPLES = SB_KEEP_SIZES,
  SB_KEEP_TEXTURES,
  SB_KEEP_UPSAMPLING,
  SB_KEEP_SCALE_SAMPLES,
  SB_KEEP_INVERT_X,
  SB_KEEP_INVERT_Y,
  SB_KEPT,
};

/* Who makes the picture. In between, for a few pictures, neither: FSR 2 puts its
 * settings back at the first picture without it, and the plug-in forgets that its numbers are set.
 * `wish` is what the user wants, `phase` what happens, and `now` in agent/pssr1.c only follows
 * `wish`. */
enum { SB_GAME, SB_TO_QSSR, SB_QSSR, SB_TO_GAME };
enum { SB_TABLE = 26 }; /* a setting's table: 24 functions, then nothing */

typedef struct {
  pssr1_state pssr;        /* must be first */
  uint32_t main;           /* what agent/pssr1.c takes for the thread's number */
  volatile uint32_t wish;  /* QSSR is wanted: it comes when the mode allows it */
  volatile uint32_t phase; /* one of the four above */
  volatile uint32_t rest;  /* controller reads until its next step */
  volatile uint32_t stubborn;
  uint32_t interfered;
  uint32_t waited;     /* controller reads after `rest`, for a picture that does not come */
  uint32_t marked;     /* see mark_textures */
  float kept[SB_KEPT]; /* the game's own */
  uint32_t kept_flags[SB_KEPT];
  uint32_t is_kept[SB_KEPT];
  void *table[SB_TABLE]; /* the PSSR setting's, while QSSR has its turn */
  volatile uint32_t is_us;
} sb_state;
