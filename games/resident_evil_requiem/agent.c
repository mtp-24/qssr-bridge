/* Resident Evil Requiem's engine switches between FSR 1 and PSSR. We borrow its live request while
 * QSSR is wanted and leave its saved options alone. SPDX-License-Identifier: GPL-3.0-or-later */
#include "agent.h"
#include QB_BUILD_HEADER

#define me                    (*(rq_state *)qb_slot)
#define FIELD(type, ptr, off) (*(type volatile *)((ptr) + (off)))
#define GLOBAL(off)           FIELD(uint8_t *, qb.game, off)

enum { STOCK, REQUESTED, RESTORING };
enum {
  THREAD = 2,
  READS = 180, /* timeout units for the experimental profile */
  WAIT_FRAMES = 3 * READS,
  FSR1 = 3,
  PSSR = 10,
  PSSR_1080P = 4,
  ASKED_KIND = 8,
  ASKED_ENABLED = 0xc,
  USED_KIND = 0,
  USED_ENABLED = 8,
  USED_POLICY = 9,
  USED_QUALITY = 0x10,
  USED_AVAILABLE = 0x28,
  USED_UPSCALER = 0x38,
  USED_REQUEST = 0x48,
  USED_CHANGING = 0x50,
  DEVICE_PSSR_READY = 0x845,
  DEVICE_PSSR_CONTEXT = 0x868,
};

const qssr_size qb_size = QSSR_2160P_FROM_1080P;
const pssr1_facts pssr1_game = {
    .asks_module = RQ_ASKS_MODULE,
    .second = READS,
    .reads_per_picture = 3,
    .memory = 0x10000,
    .keep_free = 16u << 20,
};

typedef struct {
  uint8_t *asked, *used, *device, *policy;
} objects;

static uint8_t *follow(uint8_t *p, unsigned off) {
  return p ? FIELD(uint8_t *, p, off) : 0;
}

static int find(objects *o) {
  uint8_t *renderer = GLOBAL(RQ_RENDERER), *upscaling = GLOBAL(RQ_UPSCALING);
  o->device = follow(follow(renderer, RQ_RENDERER_DEVICE), 8);
  o->policy = follow(renderer, 0x1950);
  o->asked = follow(upscaling, 8);
  o->used = follow(GLOBAL(RQ_ACTIVE), 8);
  return o->device && o->asked && o->used && follow(o->used, USED_REQUEST) == upscaling &&
         follow(follow(o->asked, 0), 8) == o->used;
}

static int uses(const objects *o, uint32_t kind) {
  return FIELD(uint32_t, o->used, USED_KIND) == kind && !FIELD(uint32_t, o->used, USED_CHANGING) &&
         follow(o->used, USED_UPSCALER);
}

static int fits(const objects *o) {
  return FIELD(uint8_t, o->device, 0x10) == 1 || (FIELD(uint32_t, o->device, 8) == qb_size.out_w &&
                                                  FIELD(uint32_t, o->device, 0xc) == qb_size.out_h);
}

static int started(const objects *o) {
  return FIELD(uint8_t, o->device, DEVICE_PSSR_READY) == 1 &&
         follow(o->device, DEVICE_PSSR_CONTEXT);
}

static int same_objects(const objects *o) {
  return (uintptr_t)o->asked == me.asked && (uintptr_t)o->used == me.used;
}

static int our_request(const objects *o) {
  return FIELD(uint32_t, o->asked, ASKED_KIND) == PSSR &&
         FIELD(uint8_t, o->asked, ASKED_ENABLED) == 1 && !FIELD(uint8_t, o->used, USED_POLICY);
}

static int replace_kind(const objects *o, uint32_t from, uint32_t to) {
  return __atomic_compare_exchange_n(&FIELD(uint32_t, o->asked, ASKED_KIND), &from, to, 0,
                                     __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}

static int replace_flag(volatile uint8_t *flag, uint8_t from, uint8_t to) {
  return __atomic_compare_exchange_n(flag, &from, to, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
}

static void restore(const objects *o, int enabled, int suspended) {
  int same_request = (uintptr_t)o->asked == me.asked;
  /* The rendering thread can consume the request as soon as its kind changes. */
  int returning = same_request && same_objects(o) && !me.stock_policy &&
                  FIELD(uint32_t, o->asked, ASKED_KIND) == PSSR;
  __atomic_store_n(&me.restore_quality, returning, __ATOMIC_RELAXED);
  __atomic_store_n(&me.phase, RESTORING, __ATOMIC_RELEASE);
  int ours = same_request && replace_kind(o, PSSR, me.stock_kind);
  if (!ours)
    __atomic_store_n(&me.restore_quality, 0, __ATOMIC_RELEASE);
  if (ours && enabled)
    replace_flag(&FIELD(uint8_t, o->asked, ASKED_ENABLED), 1, 0);
  if (suspended && (ours || !same_request) && (uintptr_t)o->used == me.used)
    replace_flag(&FIELD(uint8_t, o->used, USED_POLICY), 0, 1);
  me.waiting_read = qb.pad_reads;
}

static void request(const objects *o) {
  if (!fits(o) || !uses(o, FSR1) || !FIELD(uint8_t, o->used, USED_ENABLED))
    return;
  me.stock_kind = FIELD(uint32_t, o->asked, ASKED_KIND);
  me.stock_enabled = FIELD(uint8_t, o->asked, ASKED_ENABLED);
  me.stock_policy = FIELD(uint8_t, o->used, USED_POLICY);
  me.stock_quality = FIELD(uint32_t, o->used, USED_QUALITY);
  if (me.stock_policy > 1 || me.stock_enabled > 1 || me.stock_kind == PSSR ||
      (me.stock_policy ? !o->policy : me.stock_kind != FSR1 || !me.stock_enabled))
    return;
  me.asked = (uintptr_t)o->asked;
  me.used = (uintptr_t)o->used;
  me.policy = (uintptr_t)o->policy;
  if (me.stock_policy) {
    me.policy_mode = FIELD(uint32_t, o->policy, 0x10);
    me.policy_quality = FIELD(uint32_t, o->policy, 0x14);
  }
  __atomic_store_n(&me.phase, REQUESTED, __ATOMIC_RELEASE);
  if (!replace_kind(o, me.stock_kind, PSSR)) {
    __atomic_store_n(&me.phase, STOCK, __ATOMIC_RELEASE);
    return;
  }
  qb.reset = 1;
  qb.streak = 0;
  me.waiting_read = qb.pad_reads;
  me.frame = qb.frames;
  int enabled = !me.stock_enabled && replace_flag(&FIELD(uint8_t, o->asked, ASKED_ENABLED), 0, 1);
  if ((!me.stock_enabled && !enabled) ||
      (me.stock_policy && !replace_flag(&FIELD(uint8_t, o->used, USED_POLICY), 1, 0))) {
    restore(o, enabled, 0);
    qb.want = 0;
  }
}

static int policy_changed(const objects *o) {
  return me.stock_policy &&
         ((uintptr_t)o->policy != me.policy || FIELD(uint32_t, o->policy, 0x10) != me.policy_mode ||
          FIELD(uint32_t, o->policy, 0x14) != me.policy_quality);
}

static void update(void) {
  objects o;
  uint32_t phase = __atomic_load_n(&me.phase, __ATOMIC_ACQUIRE);
  int timed_out = qb.pad_reads - me.waiting_read > WAIT_FRAMES;
  if (!find(&o))
    return;
  if (phase != STOCK && !same_objects(&o)) {
    if (phase == REQUESTED)
      restore(&o, !me.stock_enabled, me.stock_policy);
    __atomic_store_n(&me.phase, STOCK, __ATOMIC_RELEASE);
    qb.want = 0;
    return;
  }
  if (phase == REQUESTED) {
    if (qb.frames != me.frame) {
      me.frame = qb.frames;
      me.waiting_read = qb.pad_reads;
      timed_out = 0;
    }
    if (!qb.want || qb.step == QB_FAILED || !fits(&o) || !our_request(&o) || policy_changed(&o) ||
        timed_out) {
      restore(&o, !me.stock_enabled, me.stock_policy);
      qb.want = 0;
    }
  } else if (phase == RESTORING) {
    if (!timed_out && (FIELD(uint32_t, o.used, USED_KIND) == PSSR ||
                       __atomic_load_n(&me.restore_quality, __ATOMIC_ACQUIRE)))
      return;
    __atomic_store_n(&me.phase, STOCK, __ATOMIC_RELEASE);
  } else if (me.wish && qb.want && qb.step == QB_READY) {
    request(&o);
  }
}

void requiem_pssr_takes(void *upscaler) {
  objects o;
  if (__atomic_load_n(&me.phase, __ATOMIC_ACQUIRE) != STOCK && find(&o) && same_objects(&o) &&
      FIELD(uint32_t, o.used, USED_KIND) == PSSR)
    FIELD(uint32_t, o.used, USED_QUALITY) = PSSR_1080P;
  ((void (*)(void *))(qb.game + RQ_PSSR_TAKES))(upscaler);
}

static void restore_quality(void) {
  objects o;
  if (__atomic_load_n(&me.phase, __ATOMIC_ACQUIRE) == RESTORING && find(&o) && same_objects(&o) &&
      FIELD(uint32_t, o.used, USED_KIND) == FSR1 && FIELD(uint32_t, o.asked, ASKED_KIND) == FSR1 &&
      !FIELD(uint8_t, o.used, USED_POLICY) &&
      __atomic_load_n(&me.restore_quality, __ATOMIC_ACQUIRE)) {
    uint32_t zero = 0;
    __atomic_compare_exchange_n(&FIELD(uint32_t, o.used, USED_QUALITY), &zero, me.stock_quality,
                                0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
    __atomic_store_n(&me.restore_quality, 0, __ATOMIC_RELEASE);
  }
}

void requiem_fsr1_takes(void *upscaler) {
  restore_quality();
  ((void (*)(void *))(qb.game + RQ_FSR1_TAKES))(upscaler);
}

int pssr1_game_setting(void) {
  return me.wish ? PSSR1_ON : PSSR1_OFF;
}
int pssr1_game_set(int on) {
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
  return find(&o) && fits(&o) && uses(&o, FSR1) &&
         (started(&o) ||
          (!FIELD(uint8_t, o.device, DEVICE_PSSR_READY) && !follow(o.device, DEVICE_PSSR_CONTEXT)));
}
void pssr1_game_start(void) {
  objects o;
  if (!find(&o))
    return;
  if (!started(&o) && ((uint8_t (*)(void *))(qb.game + RQ_START))(o.device) == 1)
    FIELD(uint8_t, o.device, DEVICE_PSSR_READY) = 1;
  if (started(&o))
    FIELD(uint8_t, o.used, USED_AVAILABLE + PSSR) = 1;
}
int pssr1_game_is_up(void) {
  objects o;
  return find(&o) && started(&o);
}

int requiem_pad_read(int handle, void *data) {
  if (__atomic_exchange_n(&me.busy, 1, __ATOMIC_ACQUIRE))
    return qb.pad_read(handle, data);
  me.thread = THREAD;
  qb.thread = (const uint8_t *)&me.thread;
  int result = pssr1_pad_read(handle, data);
  if (me.pssr.on)
    update();
  __atomic_store_n(&me.busy, 0, __ATOMIC_RELEASE);
  return result;
}
