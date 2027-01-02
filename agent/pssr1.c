/* Sony's PSSR 1 calls, answered by QSSR, and the switch. The game's own start-up of that upscaler
 * runs once, on its main thread, and hears "yes, a Pro" only there. Then the game's own setting
 * switches between its upscaler and ours. SPDX-License-Identifier: GPL-3.0-or-later */
#include "pssr1.h"

#define me (*(pssr1_state *)qb_slot)
#define CALLED_FROM(off)                                                                           \
  ((uint64_t)((uint8_t *)__builtin_return_address(0) - qb.game) == (uint64_t)(off))

enum {
  /* Sony's own error codes, which the game already handles */
  E_ARGUMENT = (int)0x8a810009,
  E_SPACE = (int)0x8a810006,
  E_OFF = (int)0x8a810001,
  MAIN_THREAD = 2,
  /* in seconds */
  SETTLE = 20,
  START_REST = 5, /* after the upscaler's start-up, before QSSR may go on */
  PATIENCE = 180, /* for the game's graphics */
  STACK_NEED = 0x18000,
  NOP = (int)0xffff1000, /* a filler of one word */
};
#define KEEP_FREE (64ull << 20)

static uint32_t u32(const uint8_t *p, int off) {
  uint32_t v;
  __builtin_memcpy(&v, p + off, 4);
  return v;
}
static float f32(const uint8_t *p, int off) {
  float v;
  __builtin_memcpy(&v, p + off, 4);
  return v;
}
static void *ptr(const uint8_t *p, int off) {
  void *v;
  __builtin_memcpy(&v, p + off, 8);
  return v;
}

/* ---- answers to the game's PSSR calls ---- */

int pssr1_ok(void) {
  return 0;
}

int pssr1_memory(void *need, const void *settings) {
  (void)settings;
  if (!need)
    return E_ARGUMENT;
  uint64_t *n = need, size = pssr1_game.memory;
  n[0] = size;
  n[1] = size ? 0x10000 : 0; /* its alignment */
  n[2] = size != 0;          /* how many such blocks */
  return 0;
}

int pssr1_create(void **object, const void *settings) {
  (void)settings;
  if (!object)
    return E_ARGUMENT;
  *object = qb_slot; /* never looked into, only handed back to us */
  return 0;
}

/* log2(drawn width / output width) - 1, like Sony's */
int pssr1_mipmap_bias(void *context, float *bias, uint32_t width, uint32_t height) {
  (void)context, (void)height;
  if (!bias || !width)
    return E_ARGUMENT;
  double ratio = (double)width / QB_SIZE.out_w, one = 1, log;
  __asm__("fldl %1; fldl %2; fyl2x; fstpl %0" : "=m"(log) : "m"(one), "m"(ratio) : "st", "st(1)");
  *bias = (float)log - 1;
  return 0;
}

int pssr1_packet_size(void *context, uint32_t *words) {
  (void)context;
  if (!words)
    return E_ARGUMENT;
  if (!me.on)
    return E_OFF;
  *words = QSSR_FRAME_WORDS;
  return 0;
}

/* On an error the game does not send the space; the fillers are only in case it ever does. */
static int refuse(uint32_t *at, uint32_t room, const char *why, int code) {
  for (uint32_t i = 0; i < room; i++)
    at[i] = (uint32_t)NOP;
  qb_refuse(why);
  return code;
}

/* Sony's own step from PSSR 1 to 2 makes it from two of the old numbers. In FF7 Rebirth that is 12:
 * closer to the game's picture in dark places than 1, and the same elsewhere. */
static float pre_exposure(const uint8_t *p) {
  float v = 300 * f32(p, 0x64) / f32(p, 0x68);
  return v >= 1e-4f && v <= 1e4f ? v : 1; /* also when it is no number */
}

/* One frame: Sony's PSSR 1 parameters to QSSR's. later: how far everything behind the drawn size is
 * moved compared with the "900" kind. */
static int dispatch(const void *packet, const uint8_t *p, int later) {
  if (!me.on)
    return E_OFF;
  if (!p || !packet) {
    qb_refuse("missing argument");
    return E_ARGUMENT;
  }
  uint32_t *at = ptr(packet, 0), room = u32(packet, 8);
  if (!at || (uintptr_t)at & 3 || room < QSSR_FRAME_WORDS) {
    qb_refuse("too little command space");
    return E_SPACE;
  }
  qb_frame f = {
      .images = {ptr(p, 0), ptr(p, 8), ptr(p, 0x10), ptr(p, 0x20)},
      .width = u32(p, 0xf0),
      .height = u32(p, 0xf4),
      .jitter = {f32(p, 0xf8 + later), f32(p, 0xfc + later)},
      .motion_scale = {f32(p, 0x100 + later), f32(p, 0x104 + later)},
      .motion_offset = {f32(p, 0x108 + later), f32(p, 0x10c + later)},
      .near = f32(p, 0xe8),
      .far = f32(p, 0xec),
      .pre_exposure = pre_exposure(p),
      .reset = p[0x114 + later] != 0 || qb.reset,
  };
  const char *why = later && (u32(p, 0xf8) || u32(p, 0xfc)) ? "drawn at an offset in its image"
                                                            : qb_record(&f, at);
  if (why)
    return refuse(at, room, why, qb.code >> 31 ? (int)qb.code : E_ARGUMENT);
  for (uint32_t i = QSSR_FRAME_WORDS; i < room; i++)
    at[i] = (uint32_t)NOP; /* the game sends all it reserved */
  qb_flush(at, room * 4ull);
  me.exposure[0] = f32(p, 0x64);
  me.exposure[1] = f32(p, 0x68);
  me.resets += p[0x114 + later] != 0;
  qb.reset = 0;
  qb.frames++;
  return 0;
}

/* The "900" kind, and the "1100" kind of newer SDKs: that one has eight bytes more behind the drawn
 * size. They look like the drawn part's place in its image; the one game studied writes 0. */
int pssr1_dispatch(void *context, const void *packet, const void *parameters) {
  (void)context;
  return dispatch(packet, parameters, 0);
}
int pssr1_dispatch_1100(void *context, const void *packet, const void *parameters) {
  (void)context;
  return dispatch(packet, parameters, 8);
}

/* ---- the two questions of the game's start-up ---- */

int pssr1_is_pro(void) {
  return me.starting && CALLED_FROM(pssr1_game.asks_pro) ? 1 : me.is_pro();
}

int pssr1_load_module(uint32_t id) {
  return me.starting && CALLED_FROM(pssr1_game.asks_module) ? 0 : me.load_module(id);
}

/* ---- the start-up ---- */

static void start_upscaler(void) {
  if (!pssr1_game_is_ready()) {
    qb_give_up("the game's upscaler is in use already", 0);
    return;
  }
  me.starting = 1;
  pssr1_game_start();
  me.starting = 0;
  if (!pssr1_game_is_up()) {
    qb_give_up("the game's upscaler did not start", 0);
    return;
  }
  qb.reset = 1;
  me.on = 1;
  me.flipped_at = qb.pad_reads;
  me.rest = START_REST * pssr1_game.second;
  qb.want = qb.start_on;
  qb.step = QB_READY;
}

/* ---- on the game's main thread, at each controller read ---- */

/* Readable and writable stack below here, as far as it matters. 0: the system doesn't say. */
static uint32_t stack_left(void) {
  uint64_t here = (uint64_t)__builtin_frame_address(0), at = here;
  for (int i = 0; i < 16; i++) {
    uint64_t from = 0, to = 0;
    uint32_t protection = 0;
    if (qb.query((void *)at, &from, &to, &protection) || at < from || at >= to ||
        (protection & 3) != 3)
      break;
    if (here - from >= STACK_NEED)
      return STACK_NEED;
    at = from - 16;
  }
  return at == here ? 0 : (uint32_t)(here - at - 16);
}

static void set_up(void) {
  if (qb.last_step == QB_NEW)
    return;
  if (qb.step == QB_NEW) {
    if (qb.pad_reads < SETTLE * pssr1_game.second || qb.pad_reads % pssr1_game.second)
      return;
    me.stack = stack_left();
    if (me.stack && me.stack < STACK_NEED) {
      qb_give_up("too little stack", me.stack);
      return;
    }
  }
  if (qb.step == QB_QSSR_READY) {
    if (qb.last_step >= QB_READY)
      start_upscaler();
    return;
  }
  uint64_t keep_free = pssr1_game.keep_free ? pssr1_game.keep_free : KEEP_FREE;
  if (qb_setup(pssr1_game_is_ready(), keep_free) == QB_AGAIN && qb.step == QB_NEW &&
      ++me.tries >= PATIENCE)
    qb_give_up("the game's graphics or its upscaler setting is not as expected", qb.error);
}

/* The game changed its setting itself: follow it. */
static void follow_game(int on) {
  me.now = (uint32_t)on;
  me.frames_seen = qb.frames;
  me.frame_at = 0;
  qb.want = me.now;
  if (me.now) {
    qb.reset = 1;
    qb.streak = 0;
  } else {
    pssr1_game_went_off();
  }
  me.changed++;
}

static void flip(void) {
  if (!pssr1_game_is_up()) {
    qb_give_up("the game's upscaler went away", 0);
    return;
  }
  uint32_t on = !me.now;
  if (on) {
    if (pssr1_game_prepare()) {
      me.limited_at = qb.pad_reads;
      if (!me.prepared_at)
        me.prepared_at = qb.pad_reads;
    }
    /* a game that keeps setting its own size does not hold this up for ever */
    if (me.prepared_at && qb.pad_reads - me.limited_at < pssr1_game.second / 2 &&
        qb.pad_reads - me.prepared_at < 3 * pssr1_game.second)
      return;
    me.prepared_at = 0;
    qb.reset = 1;
    qb.streak = 0;
  }
  me.frames_seen = qb.frames;
  me.frame_at = 0;
  if (pssr1_game_set((int)on)) {
    qb_give_up("the game's setting did not change", 0);
    return;
  }
  me.now = on;
  me.flipped_at = qb.pad_reads;
  me.rest = pssr1_game.second;
}

static void look_after_switch(void) {
  int setting = pssr1_game_setting();
  if (setting == PSSR1_GONE) {
    qb_give_up("the game's setting went away", 0);
    return;
  }
  if (setting == PSSR1_ANOTHER) {
    qb_give_up("the game chose another upscaler", 0);
    return;
  }
  if ((setting == PSSR1_ON) != (me.now != 0))
    follow_game(setting == PSSR1_ON);
  if (me.prepared_at && (me.now || !qb.want)) {
    me.prepared_at = 0;
    if (!me.now)
      pssr1_game_went_off();
  }
  if (me.now && pssr1_game_hold()) {
    qb_give_up("the game does not let its settings be changed", 0);
    return;
  }
  int soon = me.flipped_at && qb.pad_reads - me.flipped_at < me.rest;
  /* after a trip there is no picture: back at once */
  if ((qb.want != 0) != (me.now != 0) && (!soon || qb.tripped))
    flip();
  if (qb.frames != me.frames_seen) {
    me.frames_seen = qb.frames;
    me.frame_at = qb.pad_reads;
  }
  qb.drawing = me.now && me.frame_at && qb.pad_reads - me.frame_at < pssr1_game.second;
}

/* Given up while the setting is still ours: the picture would stay frozen, so keep asking. */
static void rescue_picture(void) {
  if (!me.on || qb.pad_reads % 64)
    return;
  int setting = pssr1_game_setting();
  if (setting == PSSR1_ON) {
    pssr1_game_set(0);
  } else if (setting != PSSR1_GONE) {
    pssr1_game_went_off();
    me.now = 0;
    qb.drawing = 0;
  }
}

int pssr1_pad_read(int handle, void *data) {
  int result = qb.pad_read(handle, data);
  uint32_t tag = u32(qb_thread() - pssr1_game.thread_tag, 0);
  if (tag != MAIN_THREAD) {
    me.other_tag = tag;
    me.other_threads++;
    return result;
  }
  if (me.starting) /* the start-up itself is on this thread */
    return result;
  qb.pad_reads++;
  qb.pictures = qb.pad_reads / pssr1_game.reads_per_picture;
  if (qb.step == QB_FAILED) {
    rescue_picture();
  } else if (qb.step == QB_READY) {
    if (qb_switch_pressed(handle, result, data))
      qb_flip();
    look_after_switch();
  } else {
    set_up();
  }
  return result;
}
