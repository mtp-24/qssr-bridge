/* The agent: our code inside the game. tools/build_agent.py links it, with one game's agent.c, for
 * unused places in the QSSR library, so it has no imports, no allocation and no writable data. All
 * it needs is in one state block; the payload fills it in and writes its address to qb_slot before
 * anything in the game leads here.
 *
 * The payload reads the same block to say what happens, so this header is shared.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../core/qssr_library.h"
#include "../core/qssr_sizes.h"
#include "command_check.h"
#include <stdint.h>

#define QB_STATE_VERSION 7u

/* How far the set-up is. `last_step` in the state says where to stop (test builds). */
enum {
  QB_NEW,          /* waiting for the game's graphics */
  QB_START_QSSR,   /* free memory is enough */
  QB_MAKE_CONTEXT, /* QSSR has started */
  QB_QSSR_READY,   /* it has its memory and context */
  QB_READY,        /* the game's side is ready too: the switch works */
  QB_FAILED,       /* given up; `why` and `error` say why */
};

enum { QB_SHARPEST = 10 };

enum {
  QB_IMAGE_OUTPUT,
  QB_IMAGE_COLOUR,
  QB_IMAGE_MOTION,
  QB_IMAGE_DEPTH,
  QB_IMAGES,
};

/* Places in the game's libSceAgc, which says whether its sceAgcInit has anything left to do. The
 * payload finds them (payload/agc.c). All are offsets from the library's start. */
typedef struct {
  uint32_t version;  /* 32 bits: the one it was started with */
  uint32_t second;   /* 32 bits: 0 */
  uint32_t ready;    /* a byte: 1 when started */
  uint32_t fresh;    /* a byte: 0 when started */
  uint32_t list;     /* 64 bits: 0 */
  uint32_t code_end; /* its code and GPU programs end here */
} qb_agc_places;

typedef struct {
  /* the payload fills this in */
  uint32_t version, len;
  uint8_t *game; /* where the program is loaded */
  uint8_t *agc;  /* libSceAgc */
  qb_agc_places agc_places;
  uint64_t direct_memory; /* its size */
  int (*allocate)(uint64_t from, uint64_t to, uint64_t len, uint64_t align, int type, uint64_t *at);
  int (*query)(const void *at, uint64_t *from, uint64_t *to, uint32_t *protection);
  int (*available)(uint64_t from, uint64_t to, uint64_t align, uint64_t *at, uint64_t *len);
  int (*pad_read)(int handle, void *data);
  const uint8_t *thread; /* 0: ask the CPU; tests set it */
  uint32_t last_step;
  uint32_t start_on; /* 1: QSSR goes on by itself when ready */

  /* the set-up's report */
  volatile uint32_t step, error;
  const char *volatile why;
  uint64_t free_memory, physical, context, block;
  qb_range allowed[3]; /* the only memory QSSR's commands may use */

  /* the switch */
  volatile uint32_t want;    /* QSSR wanted */
  volatile uint32_t drawing; /* QSSR makes the picture now */
  volatile uint32_t tripped; /* it switched itself off */
  volatile uint32_t presses, held_by, failed_reads, hidden, hidden_for;
  volatile uint32_t no_buttons; /* 1: the player wants L3 + D-pad left to the game */
  volatile uint32_t pad_reads;

  volatile uint32_t sharpness; /* QSSR's own sharpening, in tenths; 0: off */
  volatile uint32_t sharpness_presses;
  /* The drawing size wanted: which one of the game's list (qb_game's `sizes`), and how many there
   * are. The game's own agent brings it about. */
  volatile uint32_t size, sizes;
  volatile uint32_t size_presses;
  volatile uint32_t size_changes; /* so often it changed; only for a game with a limit */

  /* What the settings page asks for. Only the payload writes `request`: QB_REQUEST in the lower
   * half, all its bits turned round in the upper one, so that half of a write counts as none.
   * `served` is the lower half of the last one that was done. */
  volatile uint64_t request;
  volatile uint32_t served;

  /* frames */
  volatile uint32_t reset; /* 1: the next frame starts without history */
  volatile uint32_t frames, refused, streak, refused_at, code, other_size, pictures;
  const char *volatile refusal;
  uint32_t images[QB_IMAGES][8]; /* the last frame's image descriptors */
  uint32_t width, height;        /* and the size it was drawn at */
  qssr_size runtime_size;        /* optional override set by agent; zero = use qb_size */
} qb_state;

/* Each part is one more than what is asked for, and 0 when nothing is. `n` counts the requests,
 * from 1 up. */
#define QB_REQUEST(n, on, buttons, sharpness, size)                                                \
  ((uint32_t)(n) << 16 | (uint32_t)(size) << 8 | (uint32_t)(sharpness) << 4 |                      \
   (uint32_t)(buttons) << 2 | (uint32_t)(on))

extern __attribute__((visibility("hidden"))) qb_state *qb_slot; /* agent.ld says where */
extern __attribute__((visibility("hidden"))) uint8_t qssr_base[];
extern __attribute__((visibility("hidden"))) const qssr_size qb_size; /* each agent.c sets it */
#define qb (*qb_slot)
#ifdef QB_DYNAMIC_SIZE
#define QB_SIZE (*(qb.runtime_size.out_w ? &qb.runtime_size : &qb_size))
#else
#define QB_SIZE qb_size
#endif

/* One picture for QSSR. Every game's code fills this in from what the game would give the Pro's
 * upscaler. */
typedef struct {
  const void *images[QB_IMAGES]; /* the GPU's 32-byte image descriptors */
  uint32_t width, height;        /* drawn size */
  float jitter[2], motion_scale[2], motion_offset[2], near, far;
  float pre_exposure; /* what the game multiplied the picture by; 1 if nothing */
  int reset;
} qb_frame;

/* One step of QSSR's set-up; call it until it no longer says QB_AGAIN. */
enum { QB_DONE, QB_AGAIN, QB_GIVEN_UP };
int qb_setup(int game_is_ready, uint64_t keep_free);
int qb_give_up(const char *why, uint32_t error);

/* Records QSSR's commands for one frame at `at`, QSSR_FRAME_WORDS words, and checks them. 0 = good,
 * else why not: then nothing there may be sent. */
const char *qb_record(const qb_frame *frame, uint32_t *at);
const char *qb_frame_problem(const qb_frame *frame); /* the checks that need no recording */
void qb_refuse(const char *why);               /* counts; three close together switch QSSR off */
void qb_flush(const void *from, uint64_t len); /* out of the CPU's cache, for the GPU */

/* For the controller read: 1 = the switch was pressed just now. Hides the D-pad while L3 is held.
 */
int qb_switch_pressed(int handle, int result, void *data);
void qb_flip(void);

int qb_image_fits(const void *descriptor, uint32_t w, uint32_t h);
int qb_finite(float v);
const uint8_t *qb_thread(void);
