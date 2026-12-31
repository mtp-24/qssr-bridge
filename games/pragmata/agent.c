/* Pragmata inside the game. Capcom's RE Engine has FSR 1 and PSSR 1 as two of its upscalers, and
 * changes between them by itself when asked: agent/pssr1.c answers for PSSR, and here is how it is
 * asked. SPDX-License-Identifier: GPL-3.0-or-later */
#include "agent.h"
#include QB_BUILD_HEADER

enum { DRAWS_1080P = 4 }; /* the quality, for PSSR and for FSR 1 */
/* PSSR's quality for each of PG_SIZES (agent.h). 5 draws 1536x864, as the game does on a Pro in its
 * high frame rate mode, and 6 draws 1280x720. */
static uint32_t quality_wanted(void) {
  return qb.size == 1 ? DRAWS_1080P : qb.size == 2 ? 6 : 5;
}

/* The game reads the controller 180 times a second at 60 pictures. Whether that follows the picture
 * is not known: it was never seen at another rate. */
enum { SECOND = 180 };

const qssr_size qb_size = QSSR_2160P_FROM_1080P;
const pssr1_facts pssr1_game = {
    .asks_pro = 0, /* its start-up does not ask */
    .asks_module = PG_ASKS_MODULE,
    .thread_tag = 0, /* this game has no number there: see pragmata_pad_read */
    .second = SECOND,
    .reads_per_picture = 3,
    .memory = 0x10000,
    .keep_free = 16u << 20,
};

#define me                 (*(pg_state *)qb_slot)
#define GAME(type, off)    (*(type volatile *)(qb.game + (off)))
#define FIELD(type, p, at) (*(type volatile *)((p) + (at)))
enum {
  MAIN_THREAD = 2,
  /* in controller reads */
  REST = SECOND / 2,
  PATIENCE = 3 * SECOND,
  FIRST_PATIENCE = SECOND, /* while QSSR has not made any picture: the screen may stand still */
  LONG_REST = 10 * SECOND, /* longer with each try in a row, up to six times */
  MOST_TRIES = 20,         /* in a row: about a quarter of an hour, for long title screens */
};

/* ---- the engine's objects: any may be missing while the game starts or ends ---- */

typedef struct {
  uint8_t *device, *asked, *used, *asker;
} objects;

static uint8_t *follow(uint8_t *p, uint32_t at) {
  return p ? FIELD(uint8_t *, p, at) : 0;
}
static int find(objects *o) {
  o->device = follow(follow(GAME(uint8_t *, PG_RENDERER), PG_RENDERER_DEVICE), 8);
  o->asked = follow(GAME(uint8_t *, PG_UPSCALING), 8);
  o->used = follow(follow(o->asked, 0), 8);
  o->asker = follow(GAME(uint8_t *, PG_GRAPHICS), PG_ASKER);
  return o->device && o->asked && o->used && o->asker;
}

static int uses(const objects *o, uint32_t kind) {
  return FIELD(uint32_t, o->used, PG_USED_KIND) == kind &&
         !FIELD(uint32_t, o->used, PG_USED_CHANGE) && FIELD(void *, o->used, PG_USED_OBJECT);
}
static int is_4k(const objects *o) {
  return FIELD(uint8_t, o->device, PG_DEVICE_IS_4K) == 1 ||
         (FIELD(uint32_t, o->device, PG_DEVICE_OUTPUT) == qb_size.out_w &&
          FIELD(uint32_t, o->device, PG_DEVICE_OUTPUT + 4) == qb_size.out_h);
}
/* the game's own upscaler, and it has nothing to change */
static int is_at_rest(const objects *o) {
  return uses(o, PG_KIND_FSR1) && FIELD(uint32_t, o->asked, PG_ASKED_KIND) == PG_KIND_FSR1 &&
         FIELD(uint32_t, o->asker, PG_ASKER_WANTS) == PG_KIND_FSR1 &&
         !FIELD(uint32_t, o->asker, PG_ASKER_STEP);
}
static int has_started(const objects *o) {
  return FIELD(uint8_t, o->device, PG_DEVICE_HAS_PSSR) == 1 &&
         FIELD(void *, o->device, PG_DEVICE_CONTEXT);
}

/* ---- from one upscaler to the other ---- */

static void go(uint32_t phase, uint32_t rest) {
  me.phase = phase;
  me.rest = rest;
  me.waited = 0;
}

/* The game's own code asks for FSR 1 again, waits for it and sets its quality. */
static void to_game(const objects *o) {
  FIELD(uint32_t, o->asker, PG_ASKER_STEP) = 1;
  go(PG_TO_GAME, 0);
}
/* What that code does for its option, but for PSSR; it rests meanwhile. No option of the game
 * changes, so none is saved. The quality: see pragmata_pssr_takes. */
static void to_qssr(const objects *o) {
  FIELD(uint32_t, o->asker, PG_ASKER_STEP) = PG_ASKER_RESTS;
  me.fsr1_due = 1;
  FIELD(uint32_t, o->asked, PG_ASKED_KIND) = PG_KIND_PSSR;
  me.frames_then = qb.frames;
  qb.reset = 1;
  qb.streak = 0;
  go(PG_TO_QSSR, 0);
}
static int is_still_ours(const objects *o) {
  return FIELD(uint32_t, o->asker, PG_ASKER_STEP) == PG_ASKER_RESTS &&
         FIELD(uint32_t, o->asked, PG_ASKED_KIND) == PG_KIND_PSSR;
}

/* ---- the quality, where the engine reads it: on the thread that makes the picture ---- */

/* A change of upscaler makes the quality 0, which draws all of 3840x2160, and the new one reads it
 * at once: between the two only these functions, in the upscalers' own tables, can set it. */
static volatile uint32_t *quality(void) {
  uint8_t *used = follow(follow(follow(GAME(uint8_t *, PG_UPSCALING), 8), 0), 8);
  return used ? &FIELD(uint32_t, used, PG_USED_SCALE) : 0;
}
void pragmata_pssr_takes(void *upscaler) {
  volatile uint32_t *q = quality();
  if (q)
    *q = quality_wanted(); /* at each picture: so a new size works at once */
  ((void (*)(void *))(qb.game + PG_PSSR_TAKES))(upscaler);
}
/* once after us; then the game's own code sets the quality of its option */
void pragmata_fsr1_takes(void *upscaler) {
  volatile uint32_t *q = quality();
  if (q && me.fsr1_due && !*q) {
    *q = DRAWS_1080P;
    me.fsr1_due = 0;
  }
  ((void (*)(void *))(qb.game + PG_FSR1_TAKES))(upscaler);
}

/* at each controller read */
static void take_turns(void) {
  objects o;
  if (!find(&o))
    return;
  int fits = is_4k(&o);
  if (me.rest)
    me.rest--;
  qb.other_size = me.wish && !fits ? qb.other_size + 1 : 0; /* the payload says that QSSR waits */

  switch (me.phase) {
  case PG_GAME:
    if (me.wish && fits && !me.rest && is_at_rest(&o))
      to_qssr(&o);
    return;
  case PG_TO_QSSR:
  case PG_QSSR:
    if (!me.wish || !fits || !is_still_ours(&o)) {
      me.interfered += me.wish && fits;
      to_game(&o);
      return;
    }
    if (uses(&o, PG_KIND_PSSR)) {
      FIELD(uint8_t, o.asked, PG_ASKED_ON) = 1;
      me.phase = PG_QSSR;
    }
    if (qb.frames != me.frames_then) {
      me.no_picture = 0;
    } else if (++me.waited > (qb.frames ? PATIENCE : FIRST_PATIENCE)) {
      /* Not one picture since: a film or a loading screen, or PSSR does not work here. So the
       * game's own comes back, and QSSR tries again later, but not for ever. */
      if (++me.no_picture >= MOST_TRIES) {
        qb.want = 0;
        me.gave_up++; /* the payload tells the player */
      }
      to_game(&o);
    }
    return;
  default:
    if (is_at_rest(&o) || ++me.waited > PATIENCE)
      go(PG_GAME, me.no_picture ? LONG_REST * (me.no_picture < 6 ? me.no_picture : 6) : REST);
  }
}

/* ---- for agent/pssr1.c: the switch is a wish, and the rest is above ---- */

int pssr1_game_setting(void) {
  return me.wish ? PSSR1_ON : PSSR1_OFF;
}
int pssr1_game_set(int on) {
  if (on && !me.wish) { /* the player asks: try at once */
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
  return find(&o) && is_4k(&o) && is_at_rest(&o) &&
         (has_started(&o) || (!FIELD(uint8_t, o.device, PG_DEVICE_HAS_PSSR) &&
                              !FIELD(void *, o.device, PG_DEVICE_CONTEXT)));
}
/* The game runs it at its own start, but on a base console it gets no library there. What its
 * caller does after it is done here too: the device says that it has PSSR, and the list of
 * upscalers, made long ago, that it may be used. */
void pssr1_game_start(void) {
  objects o;
  if (!find(&o))
    return;
  if (!has_started(&o) && ((uint8_t (*)(void *))(qb.game + PG_START))(o.device) == 1)
    FIELD(uint8_t, o.device, PG_DEVICE_HAS_PSSR) = 1;
  if (has_started(&o))
    FIELD(uint8_t, o.used, PG_USED_MAY + PG_KIND_PSSR) = 1;
}
int pssr1_game_is_up(void) {
  objects o;
  return !find(&o) || has_started(&o); /* missing for a moment is not gone */
}

/* Which of its threads the game reads the controller on is not known, and it may be a different one
 * each time. All we do there is safe on any, but only on one at a time. */
int pragmata_pad_read(int handle, void *data) {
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
