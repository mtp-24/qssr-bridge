/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../agent/qb_agent.h"

/* Choices for a trial build, made with AGENT_OPTIONS (see docs/GTA-6.md):
 * GTA6_LARGE: QSSR's larger inner size, twice the time and more memory. GTA6_NO_LAYER: the extra
 * layer is left as it was before, to see what it does. */
#ifdef GTA6_LARGE
#define GTA6_QSSR_SIZE QSSR_2160P_FROM_1536P
enum { GTA6_POOL_LESS = 112 }; /* MB, in steps of 16 */
#else
#define GTA6_QSSR_SIZE QSSR_2160P_FROM_1080P
enum { GTA6_POOL_LESS = 80 };
#endif
#ifdef GTA6_NO_LAYER
enum { WITHOUT_LAYER = 1 };
#else
enum { WITHOUT_LAYER = 0 };
#endif
/* the player's choice of lines drawn, the usual one first; `drawn` in agent.c has the rest */
#define GTA6_SIZES {1080, 900, 720, 1440}
enum {
  GTA6_NSIZES = 4,
  GTA6_STOCK_SIZE = 1440 /* the game's own, without QSSR */,
  GTA6_MOST_CHANGES = 12
};

enum { GTA6_THREADS = 8, GTA6_STACK_NEED = 0x18000 };

typedef struct {
  qb_state common; /* must be first */
  void *(*execute)(void *result, uint8_t *upscaler, const uint8_t *inputs);
  uint8_t *(*last)(uint8_t *upscaler);
  void (*again)(uint8_t *upscaler);
  uint8_t *known[2];    /* the finished images when the game's upscaler last ran */
  uint64_t known_at[2]; /* and where the GPU has them: a new one may get an old one's pointer */
  volatile uint32_t remaking; /* the game was seen making its images anew */
  volatile uint32_t busy, space, odd_jitter;
  /* When the game stands still: is QSSR's picture kept for "the same picture again", how often did
   * the game ask for that, and how often was none kept? */
  volatile uint32_t saved, asked_again, not_saved;
  volatile uint32_t alone; /* the last picture is QSSR's: the game's upscaler did not run */
  /* two of the game's inputs, for the log: 1 << 16 | "extra layer" << 8 | the byte at 0x3e */
  volatile uint32_t flags;
  uint32_t kept, kept_from; /* the game's own setting for the textures; from 0: not kept */
  volatile uint32_t anew;   /* a change of size, which the next picture has to know about */
  volatile uint32_t asked, asked_at;  /* the size the player stopped at, and since which picture */
  volatile uint32_t size, changed_at; /* the drawing size: which one, and since which picture */
  volatile uint32_t made;             /* how often the game made its images */
  volatile uint32_t own_layers;       /* layers we made after the game's own upscaler */
  int32_t last_bits[2];
  /* Frames in a row on threads that are ok. QSSR draws only after enough of them, so that it does
   * not come and go while the threads are found. */
  volatile uint32_t run;
  /* The game makes its picture on any of four worker threads. Each adds itself here; the payload
   * sets `ok` when its stack is big enough. */
  struct {
    volatile uint64_t thread, stack, ok;
  } who[GTA6_THREADS];
} gta6_state;
