/* Starting QSSR inside the game, and recording its frames.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "qb_agent.h"

#define LIBRARY(type, off) (*(type volatile *)(qssr_base + (off)))
#define AGC(type, off)     (*(type volatile *)(qb.agc + (off)))

enum {
  PAGE_64K = 0x10000,
  MEMORY_TYPE = 12, /* what the library's own example uses: CPU cached, GPU readable and writable */
  GPU_READ = 0x10,
  GPU_READ_WRITE = 0x30,
  AGC_VERSION = 13,
  AGC_PROGRAM = 0x31400, /* libSceAgc's GPU program for QSSR is there in both builds we know */
  MAX_REFUSED = 3,
  STREAK_GAP = 120, /* refusals further apart than this many good frames do not add up */
  FLAG_REVERSED_DEPTH = 1,
  FLAG_SHARPEN = 8,
  SHARPEN_GROUPS = 460, /* the last pass is that much larger then, for a 4K picture */
};

const uint8_t *qb_thread(void) {
  const uint8_t *t = qb.thread;
  if (!t)
    __asm__("movq %%fs:0, %0" : "=r"(t));
  return t;
}

int qb_finite(float v) {
  return v - v == 0;
}

/* A plain 2D image of at least w x h? */
int qb_image_fits(const void *descriptor, uint32_t w, uint32_t h) {
  const uint32_t *d = descriptor;
  if (!d || (uintptr_t)d & 3)
    return 0;
  uint32_t width = (d[1] >> 30 | (d[2] & 0xfff) << 2) + 1, height = (d[2] >> 14 & 0x3fff) + 1;
  return width >= w && height >= h && (d[0] || (d[1] & 0xff));
}

void qb_flush(const void *from, uint64_t len) {
  uintptr_t p = (uintptr_t)from & ~63ull, end = (uintptr_t)from + len;
  __asm__ volatile("mfence");
  for (; p < end; p += 64)
    __asm__ volatile("clflushopt (%0)" ::"r"(p) : "memory");
  __asm__ volatile("mfence");
}

int qb_give_up(const char *why, uint32_t error) {
  qb.why = why;
  qb.error = error;
  qb.want = 0;
  qb.step = QB_FAILED;
  return QB_GIVEN_UP;
}

/* ---- the set-up ---- */

/* The one state of libSceAgc in which QSSR's own sceAgcInit finds nothing left to do. In
 * any other it would change the game's graphics set-up. `second` is a second AGC version a
 * game may have registered (an older SDK's own); it is not work left to do, so it is not
 * looked at here. */
/* 0: the state QSSR needs. Else which fact is not so: 1 version, 2 fresh, 3 ready, 4 list. */
static int agc_wrong_field(void) {
  const qb_agc_places *p = &qb.agc_places;
  if (AGC(uint32_t, p->version) != AGC_VERSION)
    return 1;
  if (AGC(uint8_t, p->fresh))
    return 2;
  if (AGC(uint8_t, p->ready) != 1)
    return 3;
  if (AGC(uint64_t, p->list))
    return 4;
  return 0;
}
static int agc_fits(void) {
  return agc_wrong_field() == 0;
}

static int wait_for_graphics(int game_is_ready, uint64_t keep_free) {
  uint64_t at = 0;
  int field = agc_wrong_field();
  if (field || !game_is_ready) {
    qb.error = (uint32_t)(field << 2 | (field == 0) << 1 | (game_is_ready != 0));
    return QB_AGAIN;
  }
  int e = qb.available(0, qb.direct_memory, PAGE_64K, &at, &qb.free_memory);
  if (e)
    return qb_give_up("the free memory can't be read", (uint32_t)e);
  if (qb.free_memory < qb_size.context_size + keep_free)
    return qb_give_up("too little free memory", (uint32_t)(qb.free_memory >> 20));
  qb.step = QB_START_QSSR;
  return QB_AGAIN;
}

static int start_qssr(void) {
  if (LIBRARY(uint32_t, QSSR_INIT_STATE))
    return qb_give_up("QSSR is not in its fresh state", LIBRARY(uint32_t, QSSR_INIT_STATE));
  int e = ((int (*)(void))(qssr_base + QSSR_INIT))();
  uint32_t hash = 0x811c9dc5;
  for (uint32_t i = 0; i < QSSR_TABLE_LEN; i++)
    hash = (hash ^ LIBRARY(uint8_t, QSSR_TABLE + i)) * 16777619;
  if (e || LIBRARY(uint32_t, QSSR_INIT_STATE) != 2 || LIBRARY(uint8_t, QSSR_READY_FLAG) != 1 ||
      hash != QSSR_TABLE_FNV)
    return qb_give_up("QSSR did not start properly", (uint32_t)e);
  if (!agc_fits())
    return qb_give_up("the graphics set-up changed while QSSR started", 0);
  qb.step = QB_MAKE_CONTEXT;
  return QB_AGAIN;
}

/* The library's own layouts. Gaps are fields that stay zero. */
typedef struct {
  uint64_t size, align, blocks;
} memory_need;
typedef struct {
  uint64_t physical, size;
} memory_block;
typedef struct {
  uint64_t zero[2];
  memory_block *blocks;
  uint64_t nblocks;
  uint64_t zero2;
  uint16_t out_w, out_h;
  uint32_t zero3[5];
} context_parameters;
typedef struct {
  uint32_t kind; /* 4 in every caller we have seen */
  uint16_t in_w, in_h;
  int32_t option; /* -1: the library's default */
  uint8_t one;
  uint8_t zero[19];
} context_settings;
_Static_assert(sizeof(context_parameters) == 0x40 && sizeof(context_settings) == 0x20, "layouts");
_Static_assert(__builtin_offsetof(context_parameters, out_w) == 0x28, "layouts");

static int gpu_may(uint64_t at, uint32_t need) {
  uint64_t from = 0, to = 0;
  uint32_t protection = 0;
  if (qb.query((void *)at, &from, &to, &protection) || at < from || at >= to)
    return 0;
  return (protection & need) == need;
}

static int make_context(void) {
  memory_need need[2] = {{0}}; /* twice the size: the library may know more fields */
  memory_block block = {0};
  context_parameters par = {.out_w = (uint16_t)qb_size.out_w, .out_h = (uint16_t)qb_size.out_h};
  context_settings set = {.kind = 4,
                          .in_w = (uint16_t)qb_size.in_w,
                          .in_h = (uint16_t)qb_size.in_h,
                          .option = -1,
                          .one = 1};
  uint64_t context = 0, size = qb_size.context_size;
  int e = ((int (*)(void *, void *, void *))(qssr_base + QSSR_CONTEXT_NEED))(need, &par, &set);
  if (e || need[0].size != size || need[0].align != PAGE_64K || need[0].blocks != 1)
    return qb_give_up("QSSR asks for another amount of memory", (uint32_t)e);
  e = qb.allocate(0, qb.direct_memory, (size + PAGE_64K - 1) & ~(uint64_t)(PAGE_64K - 1), PAGE_64K,
                  MEMORY_TYPE, &block.physical);
  if (e || block.physical >= qb.direct_memory || block.physical & (PAGE_64K - 1))
    return qb_give_up("QSSR's memory could not be reserved", (uint32_t)e);
  qb.physical = block.physical;
  block.size = size;
  par.blocks = &block;
  par.nblocks = 1;
  e = ((int (*)(void *, void *, void *))(qssr_base + QSSR_CONTEXT_CREATE))(&context, &par, &set);
  qb.context = context;
  if (e || context < qb_size.context_off || (context - qb_size.context_off) & (PAGE_64K - 1))
    return qb_give_up("QSSR's context could not be made", (uint32_t)e);

  uint64_t memory = context - qb_size.context_off, lib = (uint64_t)qssr_base;
  uint64_t agc = (uint64_t)qb.agc;
  if (!gpu_may(lib + QSSR_PROGRAMS_FIRST, GPU_READ) || !gpu_may(lib + QSSR_PROGRAMS_LAST, GPU_READ))
    return qb_give_up("the GPU may not run QSSR's programs", 0);
  if (AGC_PROGRAM >= qb.agc_places.code_end || !gpu_may(agc + AGC_PROGRAM, GPU_READ))
    return qb_give_up("the GPU may not run libSceAgc's program", 0);
  if (!gpu_may(memory, GPU_READ_WRITE) || !gpu_may(memory + size - 64, GPU_READ_WRITE))
    return qb_give_up("the GPU may not use QSSR's memory", 0);

  qb.block = memory;
  qb.allowed[0] = (qb_range){"QSSR", lib, lib + QSSR_END};
  qb.allowed[1] = (qb_range){"libSceAgc", agc, agc + qb.agc_places.code_end};
  qb.allowed[2] = (qb_range){"context", memory, memory + size};
  qb.reset = 1;
  qb_flush((void *)memory, size); /* the CPU wrote QSSR's tables, the GPU reads them */
  qb.step = QB_QSSR_READY;
  return QB_DONE;
}

int qb_setup(int game_is_ready, uint64_t keep_free) {
  if (!qb_slot || qb.version != QB_STATE_VERSION)
    return QB_GIVEN_UP;
  switch (qb.step) {
  case QB_NEW:
    return wait_for_graphics(game_is_ready, keep_free);
  case QB_START_QSSR:
    return start_qssr();
  case QB_MAKE_CONTEXT:
    return make_context();
  case QB_QSSR_READY:
  case QB_READY:
    return QB_DONE;
  default:
    return QB_GIVEN_UP;
  }
}

/* ---- frames ---- */

/* QSSR's dispatch parameters. Gaps are fields that stay zero. */
typedef struct {
  const void *images[QB_IMAGES]; /* 0x00 */
  uint64_t zero[2];
  float pre_exposure; /* 0x30 */
  uint32_t zero2[2];
  uint32_t width, height; /* 0x3c */
  float jitter[2];        /* 0x44 */
  float motion_scale[2];  /* 0x4c */
  float motion_offset[2]; /* 0x54 */
  float near, far;        /* 0x5c */
  uint8_t reset;          /* 0x64 */
  uint8_t zero3;
  uint8_t encoding; /* 0x66: 0 for every game so far */
  uint8_t zero4;
  uint32_t flags;  /* 0x68 */
  float sharpness; /* 0 to 1, with FLAG_SHARPEN */
  uint32_t zero5[4];
} qssr_dispatch;
_Static_assert(__builtin_offsetof(qssr_dispatch, width) == 0x3c, "layout");
_Static_assert(__builtin_offsetof(qssr_dispatch, near) == 0x5c, "layout");
_Static_assert(__builtin_offsetof(qssr_dispatch, reset) == 0x64, "layout");
_Static_assert(__builtin_offsetof(qssr_dispatch, flags) == 0x68, "layout");
_Static_assert(sizeof(qssr_dispatch) == 0x80, "layout");

/* Sony's command buffer. No call-back: QSSR can't ask for more space than it is given. */
typedef struct {
  uint32_t *bottom, *top, *up, *down;
  void *more, *user;
  uint32_t reserved, zero;
} command_buffer;

const char *qb_frame_problem(const qb_frame *f) {
  if (f->width > qb_size.in_w || f->height > qb_size.in_h || f->width * 5 < qb_size.out_w ||
      f->height * 5 < qb_size.out_h)
    return "render size outside QSSR's range";
  if (!qb_image_fits(f->images[QB_IMAGE_OUTPUT], qb_size.out_w, qb_size.out_h))
    return "the output image is missing or too small";
  for (int i = QB_IMAGE_COLOUR; i < QB_IMAGES; i++)
    if (!qb_image_fits(f->images[i], f->width, f->height))
      return "an input image is missing or too small";
  for (int i = 0; i < 2; i++)
    if (!qb_finite(f->jitter[i]) || !qb_finite(f->motion_scale[i]) ||
        !qb_finite(f->motion_offset[i]))
      return "a number is not usable";
  /* an endless far plane is fine */
  if (!qb_finite(f->near) || !(f->near > 0) || !(f->far > f->near))
    return "the depth range is not usable";
  if (!qb_finite(f->pre_exposure) || !(f->pre_exposure > 0))
    return "the exposure is not usable";
  return 0;
}

const char *qb_record(const qb_frame *f, uint32_t *at) {
  qb.code = 0;
  qb.width = f->width;
  qb.height = f->height;
  for (int i = 0; i < QB_IMAGES; i++)
    if (f->images[i])
      __builtin_memcpy(qb.images[i], f->images[i], sizeof qb.images[i]);
  const char *why = qb_frame_problem(f);
  if (why)
    return why;

  qssr_dispatch d __attribute__((aligned(16)));
  __builtin_memset(&d, 0, sizeof d);
  for (int i = 0; i < QB_IMAGES; i++)
    d.images[i] = f->images[i];
  for (int i = 0; i < 2; i++) {
    d.jitter[i] = f->jitter[i];
    d.motion_scale[i] = f->motion_scale[i];
    d.motion_offset[i] = f->motion_offset[i];
  }
  d.pre_exposure = f->pre_exposure;
  d.width = f->width;
  d.height = f->height;
  d.near = f->near;
  d.far = f->far;
  d.reset = f->reset != 0;
  d.flags = FLAG_REVERSED_DEPTH;
  uint32_t sharpness = qb.sharpness, groups = qb_size.groups; /* read once: a button changes it */
  if (sharpness && sharpness <= QB_SHARPEST && qb_size.out_h == 2160) {
    d.flags |= FLAG_SHARPEN;
    d.sharpness = (float)sharpness / QB_SHARPEST;
    groups += SHARPEN_GROUPS;
  }

  uint32_t *end = at + QSSR_FRAME_WORDS;
  command_buffer cb = {at, end, at, end, 0, 0, 0, 0};
  int (*dispatch)(uint64_t, void *, void *, void *) = (void *)(qssr_base + QSSR_DISPATCH);
  int e = dispatch(qb.context, &cb, &d, 0);
  if (e) {
    qb.code = (uint32_t)e;
    return "QSSR refused the frame";
  }
  if (cb.up != end || cb.down != end)
    return "QSSR used another amount of space";
  qb_commands c;
  qb_check_commands(at, QSSR_FRAME_WORDS, qb.allowed, 3, &c);
  if (c.bad) {
    qb.code = c.at;
    return c.bad;
  }
  if (c.dispatches != qb_size.dispatches || c.groups != groups || c.signals != QSSR_SIGNALS ||
      c.waits != QSSR_WAITS)
    return "not the commands measured for this size";
  return 0;
}

void qb_refuse(const char *why) {
  qb.refusal = why;
  qb.refused++;
  qb.reset = 1;
  if (!qb.want)
    return;
  if (qb.frames - qb.refused_at > STREAK_GAP)
    qb.streak = 0;
  qb.refused_at = qb.frames;
  if (++qb.streak >= MAX_REFUSED) {
    qb.tripped = 1;
    qb.want = 0;
  }
}
