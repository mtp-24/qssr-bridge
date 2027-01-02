/* Monster Hunter Wilds inside the game. Capcom's RE Engine switches cleanly between its active
 * upscaler (FSR 1 / FSR 2 / FSR 3) and PSSR 1 ("900" entry points). agent/pssr1.c answers for
 * PSSR; here we toggle asked->kind and keep quality indices valid across switches.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "agent.h"
#include QB_BUILD_HEADER

enum {
  DRAWS_1080P = 4, /* quality 4 = 0.5x = 1920x1080 on both PSSR and FSR 1 */
  OUT_4K_W = 0x45700000u, /* 3840.0f IEEE-754 bits */
  OUT_4K_H = 0x45070000u, /* 2160.0f IEEE-754 bits */
  OUT_1440P_W = 0x45200000u, /* 2560.0f IEEE-754 bits */
  OUT_1440P_H = 0x44b40000u, /* 1440.0f IEEE-754 bits */
};

/* PSSR's quality for each of MHW_SIZES (agent.h): 5 = 1536x864, 4 = 1920x1080, 6 = 1280x720. */
static uint32_t quality_wanted(void) {
  return qb.size == 1 ? DRAWS_1080P : qb.size == 2 ? 6 : 5;
}

/* Assume ~3 reads/picture at 60 fps as in Pragmata; refined once measured on console. */
enum { SECOND = 180 };

const qssr_size qb_size = QSSR_2160P_FROM_1080P;
const pssr1_facts pssr1_game = {
    .asks_pro = 0, /* MHW_START does not call sceKernelIsTrinityMode */
    .asks_module = MHW_ASKS_MODULE,
    .thread_tag = 0, /* guarded by atomic busy flag in mhw_pad_read */
    .second = SECOND,
    .reads_per_picture = 3,
    .memory = 0x10000,
    .keep_free = 16u << 20,
};

#define me                 (*(mhw_state *)qb_slot)
#define GAME(type, off)    (*(type volatile *)(qb.game + (off)))
#define FIELD(type, p, at) (*(type volatile *)((p) + (at)))
enum {
  MAIN_THREAD = 2,
  REST = SECOND / 2,
  PATIENCE = 3 * SECOND,
  FIRST_PATIENCE = SECOND,
  LONG_REST = 10 * SECOND,
  MOST_TRIES = 20,
};

/* ---- RE Engine objects: any may be null during startup/shutdown ---- */

typedef struct {
  uint8_t *device, *asked, *used;
} objects;

static uint8_t *follow(uint8_t *p, uint32_t at) {
  return p ? FIELD(uint8_t *, p, at) : 0;
}
static int find(objects *o) {
  o->device = follow(follow(GAME(uint8_t *, MHW_RENDERER), MHW_RENDERER_DEVICE), 8);
  o->asked = follow(GAME(uint8_t *, MHW_UPSCALING), 8);
  o->used = follow(follow(o->asked, 0), 8);
  return o->device && o->asked && o->used;
}

static int uses(const objects *o, uint32_t kind) {
  return FIELD(uint32_t, o->used, MHW_USED_KIND) == kind &&
         !FIELD(uint32_t, o->used, MHW_USED_CHANGE) &&
         (kind == 0 || FIELD(void *, o->used, MHW_USED_OBJECT));
}
static int is_4k(const objects *o) {
  return FIELD(uint32_t, o->device, MHW_DEVICE_OUT_W) == OUT_4K_W &&
         FIELD(uint32_t, o->device, MHW_DEVICE_OUT_H) == OUT_4K_H;
}
static int is_1440p(const objects *o) {
  return FIELD(uint32_t, o->device, MHW_DEVICE_OUT_W) == OUT_1440P_W &&
         FIELD(uint32_t, o->device, MHW_DEVICE_OUT_H) == OUT_1440P_H;
}
static int fits_output(const objects *o) {
  return is_4k(o) || is_1440p(o);
}
static int is_stock_kind(uint32_t k) {
  return k == 0 || k == MHW_KIND_FSR1 || k == MHW_KIND_FSR2 || k == MHW_KIND_FSR3;
}
static int is_at_rest(const objects *o) {
  uint32_t k = FIELD(uint32_t, o->used, MHW_USED_KIND);
  return is_stock_kind(k) && uses(o, k) && FIELD(uint32_t, o->asked, MHW_ASKED_KIND) == k &&
         !FIELD(uint8_t, o->used, MHW_USED_OVERRIDE);
}
static int is_back_at_orig(const objects *o) {
  uint32_t k = me.orig_kind;
  return is_stock_kind(k) && uses(o, k) && FIELD(uint32_t, o->asked, MHW_ASKED_KIND) == k;
}
static int has_started(const objects *o) {
  return FIELD(uint8_t, o->device, MHW_DEVICE_HAS_PSSR) == 1 &&
         FIELD(void *, o->device, MHW_DEVICE_CONTEXT);
}

/* ---- switching ---- */

static void go(uint32_t phase, uint32_t rest) {
  me.phase = phase;
  me.rest = rest;
  me.waited = 0;
}

static void to_game(const objects *o) {
  if (is_stock_kind(me.orig_kind)) {
    me.restore_due = 1;
    FIELD(uint32_t, o->asked, MHW_ASKED_KIND) = me.orig_kind;
    FIELD(uint8_t, o->asked, MHW_ASKED_ON) = (uint8_t)me.orig_on;
  }
  go(MHW_TO_GAME, 0);
}
static void to_qssr(const objects *o) {
  me.orig_kind = FIELD(uint32_t, o->asked, MHW_ASKED_KIND);
  me.orig_on = FIELD(uint8_t, o->asked, MHW_ASKED_ON);
  me.orig_scale = FIELD(uint32_t, o->used, MHW_USED_SCALE);
  me.restore_due = 0;
  FIELD(uint32_t, o->asked, MHW_ASKED_KIND) = MHW_KIND_PSSR;
  FIELD(uint8_t, o->asked, MHW_ASKED_ON) = 1;
  me.frames_then = qb.frames;
  qb.reset = 1;
  qb.streak = 0;
  go(MHW_TO_QSSR, 0);
}
static int is_still_ours(const objects *o) {
  return FIELD(uint32_t, o->asked, MHW_ASKED_KIND) == MHW_KIND_PSSR &&
         !FIELD(uint8_t, o->used, MHW_USED_OVERRIDE);
}

/* ---- quality hooks: called on the rendering thread before each upscaler reads scale ---- */

static volatile uint32_t *quality(void) {
  uint8_t *used = follow(follow(follow(GAME(uint8_t *, MHW_UPSCALING), 8), 0), 8);
  return used ? &FIELD(uint32_t, used, MHW_USED_SCALE) : 0;
}
static void restore_quality(void) {
  volatile uint32_t *q = quality();
  if (q && me.restore_due && !*q) {
    *q = me.orig_scale ? me.orig_scale : DRAWS_1080P;
    me.restore_due = 0;
  }
}

void mhw_pssr_takes(void *upscaler) {
  volatile uint32_t *q = quality();
  if (q)
    *q = quality_wanted();
  ((void (*)(void *))(qb.game + MHW_PSSR_TAKES))(upscaler);
}
void mhw_fsr1_takes(void *upscaler) {
  restore_quality();
  ((void (*)(void *))(qb.game + MHW_FSR1_TAKES))(upscaler);
}
void mhw_fsr2_takes(void *upscaler) {
  restore_quality();
  ((void (*)(void *))(qb.game + MHW_FSR2_TAKES))(upscaler);
}
void mhw_fsr3_takes(void *upscaler) {
  restore_quality();
  ((void (*)(void *))(qb.game + MHW_FSR3_TAKES))(upscaler);
}

static void take_turns(void) {
  objects o;
  if (!find(&o))
    return;
  int fits = fits_output(&o);
  if (me.rest)
    me.rest--;
  qb.other_size = me.wish && !fits ? qb.other_size + 1 : 0;

  switch (me.phase) {
  case MHW_GAME:
    if (me.wish && fits && !me.rest && is_at_rest(&o))
      to_qssr(&o);
    return;
  case MHW_TO_QSSR:
  case MHW_QSSR:
    if (!me.wish || !fits || !is_still_ours(&o)) {
      if (me.wish && fits && !is_still_ours(&o)) {
        /* The game changed its own upscaler setting; yield to it. */
        me.interfered++;
        go(MHW_TO_GAME, 0);
      } else {
        to_game(&o);
      }
      return;
    }
    if (uses(&o, MHW_KIND_PSSR)) {
      FIELD(uint8_t, o.asked, MHW_ASKED_ON) = 1;
      me.phase = MHW_QSSR;
    }
    if (qb.frames != me.frames_then) {
      me.no_picture = 0;
    } else if (++me.waited > (qb.frames ? PATIENCE : FIRST_PATIENCE)) {
      if (++me.no_picture >= MOST_TRIES) {
        qb.want = 0;
        me.gave_up++;
      }
      to_game(&o);
    }
    return;
  default:
    if (is_back_at_orig(&o) || is_at_rest(&o) || ++me.waited > PATIENCE)
      go(MHW_GAME, me.no_picture ? LONG_REST * (me.no_picture < 6 ? me.no_picture : 6) : REST);
  }
}

/* ---- for agent/pssr1.c ---- */

int pssr1_game_setting(void) {
  return me.wish ? PSSR1_ON : PSSR1_OFF;
}
int pssr1_game_set(int on) {
  if (on && !me.wish) {
    me.no_picture = 0;
    me.rest = 0;
  }
  me.wish = on != 0;
  return 0;
}
int pssr1_game_prepare(void) {
  return 0;
}
void pssr1_game_went_off(void) {
}
int pssr1_game_hold(void) {
  return 0;
}

int pssr1_game_is_ready(void) {
  objects o;
  if (!find(&o) || !fits_output(&o))
    return 0;
  qb.runtime_size = is_1440p(&o) ? (qssr_size)QSSR_1440P_FROM_1440P
                                 : (qssr_size)QSSR_2160P_FROM_1080P;
  return is_at_rest(&o) &&
         (has_started(&o) || (!FIELD(uint8_t, o.device, MHW_DEVICE_HAS_PSSR) &&
                              !FIELD(void *, o.device, MHW_DEVICE_CONTEXT)));
}
void pssr1_game_start(void) {
  objects o;
  if (!find(&o))
    return;
  if (!has_started(&o) && ((uint8_t (*)(void *))(qb.game + MHW_START))(o.device) == 1)
    FIELD(uint8_t, o.device, MHW_DEVICE_HAS_PSSR) = 1;
  if (has_started(&o))
    FIELD(uint8_t, o.used, MHW_USED_MAY + MHW_KIND_PSSR) = 1;
}
int pssr1_game_is_up(void) {
  objects o;
  return !find(&o) || has_started(&o);
}

int mhw_pad_read(int handle, void *data) {
  if (__atomic_exchange_n(&me.busy, 1, __ATOMIC_ACQUIRE)) {
    __atomic_fetch_add(&me.pssr.other_threads, 1, __ATOMIC_RELAXED);
    return qb.pad_read(handle, data);
  }
  me.main = MAIN_THREAD;
  qb.thread = (const uint8_t *)&me.main;
  int result = pssr1_pad_read(handle, data);
  if (me.pssr.on)
    take_turns();
  __atomic_store_n(&me.busy, 0, __ATOMIC_RELEASE);
  return result;
}
