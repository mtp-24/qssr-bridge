/* FF7 Rebirth inside the game. It has Sony's PSSR 1 calls, but no library to answer them on a base
 * console: agent/pssr1.c does. Here is what is this game's own.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "agent.h"
#include "../../agent/unreal.h"
#include QB_BUILD_HEADER

const qssr_size qb_size = QSSR_2160P_FROM_1080P; /* half the time of 2720x1536; see LARGEST */
const pssr1_facts pssr1_game = {
    .asks_pro = FF7R_ASKS_PRO,
    .asks_module = FF7R_ASKS_MODULE,
    .thread_tag = 0x60,
    .second = 240,
    .reads_per_picture = 4,
    .memory = 0,
};

#define GAME(type, off) (*(type volatile *)(qb.game + (off)))
#define me              (*(ff7r_state *)qb_slot)
enum { METHOD_OWN = 0, METHOD_PSSR = 2 };
/* Percent: 1536x864. The game's Performance mode stops at 50, its Pro mode with PSSR at 33.33. */
#define SMALLEST 40
/* 1920x1080. Performance mode goes up to 70.83 by itself, but mostly draws at its smallest. */
#define LARGEST     50
#define PERFORMANCE 71 /* a mode with a larger one than this is Graphics mode */

/* A whole number's setting, if it is what was studied. *values: the game thread's and render
 * thread's. */
static void *whole(uint32_t at, volatile int32_t **values) {
  void **object = GAME(void **, at);
  *values = GAME(int32_t *, at + 8);
  return object && *values && (uint8_t *)*object == qb.game + FF7R_METHOD_VT ? object : 0;
}
static void *method(volatile int32_t **values) {
  return whole(FF7R_METHOD, values);
}

/* The game's own way: it writes the game thread's value and queues the render thread's, so no frame
 * sees half a change. */
static int set_method(int value) {
  const uint16_t text[2] = {(uint16_t)('0' + value), 0};
  volatile int32_t *values;
  void *object = method(&values);
  if (!object)
    return -1;
  void (*set)(void *, const uint16_t *, uint32_t) =
      *(void **)(*(uint8_t **)object + FF7R_METHOD_SET);
  set(object, text, FF7R_METHOD_SET_BY);
  return values[0] == value ? 0 : -1;
}

int pssr1_game_setting(void) {
  volatile int32_t *values;
  if (!method(&values))
    return PSSR1_GONE;
  return values[0] == METHOD_OWN ? PSSR1_OFF : values[0] == METHOD_PSSR ? PSSR1_ON : PSSR1_ANOTHER;
}

/* ---- the drawing size: QSSR costs more than the game's own upscaler, but needs less ---- */

static void *decimal(uint32_t at, float *value) {
  void **object = GAME(void **, at);
  volatile float *values = GAME(float *, at + 8);
  if (!object || !values || (uint8_t *)*object != qb.game + FF7R_DECIMAL_VT)
    return 0;
  *value = values[0]; /* the game thread's */
  return object;
}
static uint32_t flags_of(void *setting) {
  return *(volatile uint32_t *)((uint8_t *)setting + FF7R_SETTING_FLAGS);
}
static void put(void *setting, float v, uint32_t flags) {
  unreal_put(setting, FF7R_METHOD_SET, FF7R_SETTING_FLAGS, FF7R_METHOD_SET_BY, v, flags);
}

/* Graphics mode draws far more than QSSR takes: there QSSR waits. */
static int fits(void) {
  float largest;
  return decimal(FF7R_LARGEST, &largest) && largest <= PERFORMANCE;
}

/* 1 = it was larger */
static int cap_size(void) {
  float now;
  void *largest = decimal(FF7R_LARGEST, &now);
  if (!largest || !(now > LARGEST))
    return 0;
  me.kept_largest = now;
  me.kept_largest_flags = flags_of(largest);
  put(largest, LARGEST, me.kept_largest_flags);
  me.capped = 1;
  return 1;
}

/* Lets the game draw smaller than it would by itself; how small it decides, by its frame time. */
static void restore_size(void) {
  float now;
  void *smallest = decimal(FF7R_SMALLEST, &now);
  if (me.lowered && smallest && now == SMALLEST)
    put(smallest, me.kept, me.kept_flags);
  me.lowered = 0; /* if it is not ours any more, the game has chosen another mode: leave that */
  void *largest = decimal(FF7R_LARGEST, &now);
  if (me.capped && largest && now == LARGEST)
    put(largest, me.kept_largest, me.kept_largest_flags);
  me.capped = 0;
}
static void lower_size(void) {
  float now;
  void *smallest = decimal(FF7R_SMALLEST, &now);
  if (!smallest || !(now > SMALLEST))
    return;
  me.kept = now;
  me.kept_flags = flags_of(smallest);
  put(smallest, SMALLEST, me.kept_flags);
  me.lowered = 1;
}

/* ---- the 2x2 blocks: they would throw most of QSSR's detail away. With PSSR they are off ---- */

static void restore_blocks(void) {
  volatile int32_t *values;
  void *blocks = whole(FF7R_BLOCKS, &values);
  if (me.sharpened && blocks && !values[0] && fits()) /* in Graphics mode the 0 is the game's */
    put(blocks, (float)me.kept_blocks, me.kept_blocks_flags);
  me.sharpened = 0;
}
static void remove_blocks(void) {
  volatile int32_t *values;
  void *blocks = whole(FF7R_BLOCKS, &values);
  if (!blocks || !values[0])
    return;
  me.kept_blocks = values[0];
  me.kept_blocks_flags = flags_of(blocks);
  put(blocks, 0, me.kept_blocks_flags);
  me.sharpened = 1;
}

/* What the game's mode for PSSR changes besides the upscaler. The game sets these again when the
 * player picks another mode, so this looks again at every controller read. */
static void copy_pssr_mode(int on) {
  if (on && fits()) {
    cap_size();
    lower_size();
    remove_blocks();
  } else {
    restore_size();
    restore_blocks();
  }
}

int pssr1_game_set(int on) {
  int bad = set_method(on ? METHOD_PSSR : METHOD_OWN);
  copy_pssr_mode(on && !bad);
  return bad;
}
int pssr1_game_prepare(void) {
  return fits() && cap_size();
}
void pssr1_game_went_off(void) {
  copy_pssr_mode(0);
}
int pssr1_game_hold(void) {
  copy_pssr_mode(1);
  return 0; /* QSSR works without it */
}

int pssr1_game_is_ready(void) {
  volatile int32_t *values;
  return method(&values) && !values[0] && !values[1] && !GAME(uint8_t, FF7R_STARTED) &&
         !GAME(void *, FF7R_UPSCALER_PTR);
}

void pssr1_game_start(void) {
  ((void (*)(void *))(qb.game + FF7R_START))(0);
}

int pssr1_game_is_up(void) {
  return GAME(uint8_t, FF7R_STARTED) == 1 &&
         GAME(uint8_t *, FF7R_UPSCALER_PTR) == qb.game + FF7R_UPSCALER &&
         GAME(uint8_t *, FF7R_UPSCALER) == qb.game + FF7R_UPSCALER_VT;
}
