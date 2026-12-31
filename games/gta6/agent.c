/* GTA 6 inside the game. On a Pro the game runs PSSR and not its own upscaler. The Pro's step can't
 * be called on a base console, whose Pro object was never set up, so this does the same in the
 * place of the base console's upscaler: QSSR makes the picture from the inputs the Pro's would get,
 * and the few things the game's upscaler does for the next frame are done here (layer.h has the
 * largest). If anything is odd, the game's upscaler makes the picture in the same frame.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "agent.h"
#include QB_BUILD_HEADER

/* The game draws at 1080p or less and QSSR makes 4K of it. */
const qssr_size qb_size = GTA6_QSSR_SIZE;
/* For each of GTA6_SIZES (agent.h): the size, its part of 4K, and log2 of that part, by which the
 * textures are to be sharper. The last two are floats as the game stores them. 5/12 is a little up:
 * the game cuts the size to whole numbers. */
static const uint32_t drawn[][4] = {
    {1920, 1080, 0x3f000000, 0xbf800000},
    {1600, 900, 0x3ed55556, 0xbfa1ab1c},
    {1280, 720, 0x3eaaaaab, 0xbfcae00d},
    {2560, 1440, 0x3f2aaaab, 0}, /* as without us: finished at this size too */
};
_Static_assert(sizeof drawn / sizeof *drawn == GTA6_NSIZES, "one for each size");
enum { STOCK = GTA6_NSIZES - 1 };

#define me                  (*(gta6_state *)qb_slot)
#define GAME(type, off)     (*(type volatile *)(qb.game + (off)))
#define FIELD(type, p, off) (*(type volatile *)((uint8_t *)(p) + (off)))
#define GAME_FN(type, off)  ((type)(qb.game + (off)))

enum {
  SETTLED = 120,
  /* the game's names for how an image is used next */
  STATE_READ = 0x83,
  STATE_WRITE = 0x85,
  STATE_COPY_FROM = 0x98,
  STATE_COPY_TO = 0x99,
  /* its command context: one a thread, at -0x28 of the thread's block */
  CTX_TRACKING = 0x12124,
  CTX_COMMANDS = 0x12610,
  CTX_BARRIERS = 0x12690,
  CTX_NBARRIERS = 0x1e690,
  BARRIER_SIZE = 0x18,
};
#define KEEP_FREE (16ull << 20)

/* the base console's upscaler: its object */
enum {
  UP_SIZES = 0x44,          /* width and height in, then out */
  UP_PICTURE = 0x58,        /* the finished image: its texture and two views of it */
  UP_OTHER = 0x70,          /* a second one, used only with the second pass */
  UP_SHOWN = 0x88,          /* 0, or an image to use in place of the finished one */
  UP_SECOND_PASS = 0x98,    /* 1: a last pass goes from the first image to the second */
  UP_SHARPNESS_FROM = 0xa8, /* 2: from the next */
  UP_SHARPNESS = 0xb0,      /* added to the textures' mip level: below 0 is sharper */
  UP_SCALES = 0x90,
  UP_SEEN_LIMIT = 0xa4,
  UP_SEEN = 0xa0,     /* the camera value of its last frame: a jump makes it start afresh */
  UP_NSHIFTS = 0x1c0, /* how many camera shifts it goes through */
  UP_SHIFT = 0x1b4,   /* which one each of two frames uses */
  UP_NEXT_SHIFT = 0x1c8,
  UP_KEPT_KIND = 0x9c,   /* 0: its earlier pictures are images like the finished one */
  UP_KEPT_WHICH = 0x1d0, /* the one it fills; the game swaps the two after each new picture */
  UP_KEPT = 0x278, /* two of them: the game puts the last filled one back when it stands still */
  /* its inputs */
  IN_RESET = 0x3d,
  IN_3E = 0x3e,
  IN_SEEN = 0x48,
  IN_SIZE = 0xb0,
};

int gta6_setup(void) {
  int ready = GAME(uint8_t *, GTA6_UPSCALER_IN_USE) == qb.game + GTA6_UPSCALER &&
              GAME(uint8_t *, GTA6_UPSCALER) == qb.game + GTA6_UPSCALER_VT &&
              GAME(uint32_t, GTA6_UPSCALER + 8) == 6 && GAME(uint8_t, GTA6_READY) == 1 &&
              !GAME(uint16_t, GTA6_RESETTING);
  int r = qb_setup(ready, KEEP_FREE);
  if (r == QB_DONE && qb.last_step >= QB_READY && qb.step == QB_QSSR_READY) {
    qb.want = qb.start_on;
    qb.step = QB_READY;
  }
  return r;
}

/* the game's texture object leads to the GPU's image descriptor */
static uint32_t *descriptor(uint8_t *texture) {
  uint8_t *resource = texture ? FIELD(uint8_t *, texture, 8) : 0;
  uint8_t *view = resource ? FIELD(uint8_t *, resource, 0x28) : 0;
  return view ? FIELD(uint32_t *, view, 0x18) : 0;
}

/* ---- what the game's Pro path does around its upscaler ---- */

/* tells the state tracker how an image will be used next */
static void transition(uint8_t *ctx, uint8_t *texture, uint32_t state) {
  uint8_t *resource = FIELD(uint8_t *, texture, 8);
  if ((uint16_t)(FIELD(uint16_t, resource, 0x12) - 1) >= GAME(uint16_t, GTA6_TRACKED))
    return;
  FIELD(uint8_t, ctx, CTX_TRACKING) = 1;
  uint64_t range = (uint64_t)FIELD(uint32_t, texture, 0x1c) << 32 | FIELD(uint32_t, texture, 0x18);
  GAME_FN(void (*)(uint8_t *, uint32_t, uint8_t *, uint64_t, uint32_t), GTA6_TRANSITION)
  (ctx, state == STATE_COPY_TO, resource, range, state); /* 1: its old contents are not needed */
}

/* writes the waits that needs into the command buffer, one group of a kind at a time */
static void write_barriers(uint8_t *ctx) {
  uint8_t *entries = ctx + CTX_BARRIERS;
  FIELD(uint8_t, ctx, CTX_TRACKING) = 1;
  uint32_t n = FIELD(uint32_t, ctx, CTX_NBARRIERS), from = 0;
  if (!n)
    return;
  GAME_FN(void (*)(uint8_t *, uint8_t *, uint64_t), GTA6_SORT)
  (entries, entries + n * (uint64_t)BARRIER_SIZE, n);
#define KIND(i) (FIELD(uint32_t, entries, (i) * (uint64_t)BARRIER_SIZE) >> 30)
  for (uint32_t i = 1; i <= n; i++) {
    if (i < n && KIND(i) == KIND(from))
      continue;
    GAME_FN(void (*)(uint8_t *, uint8_t *, uint32_t), GTA6_BARRIERS)
    (ctx + CTX_COMMANDS, entries + from * (uint64_t)BARRIER_SIZE, i - from);
    from = i;
  }
#undef KIND
  FIELD(uint32_t, ctx, CTX_NBARRIERS) = 0;
  FIELD(uint64_t, ctx, CTX_NBARRIERS + 8) = 0;
}

static void clear_256(uint8_t *ctx, uint32_t off) {
  for (uint32_t i = 0; i < 0x100; i += 8)
    FIELD(uint64_t, ctx, off + i) = 0;
}

static void copy_inverted(uint8_t *ctx, uint32_t to, uint32_t from, uint32_t bytes) {
  for (uint32_t i = 0; i < bytes; i += 4)
    FIELD(uint32_t, ctx, to + i) = ~FIELD(uint32_t, ctx, from + i);
}

/* What the next function writes, as a list to save code: where, how many bytes, and the value, over
 * and over. */
#define NONE 0x3400000034000000ull
static const struct {
  uint32_t at, bytes;
  uint64_t value;
} forgotten[] = {
    {0x49067, 1, 0},
    {0x49040, 16, 0},
    {0x49050, 8, ~0ull},
    {0x49058, 8, 0xffffffff},
    {0x49060, 5, ~0ull},
    {0x1e728, 36, 0},
    {0x12240, 16, 0},
    {0x1228c, 1, 0xff},
    {0x1228e, 2, 0x1ff},
    {0x12298, 2, 0x1ff},
    {0x1229a, 2, 0x100},
    {0x1229d, 1, 0xff},
    {0x12230, 16, NONE},
    {0x12290, 8, 0},
    {0x123b0, 8, 0x3fffffdffffull},
    {0x123b8, 8, 0x3720002f0ffull},
    {0x12568, 4, 0},
    {0x12590, 64, NONE},
    {0x12608, 1, 0},
    {0x18, 8, 0},
    {0x20, 5, ~0ull}, /* the rest of these bits stays */
};

/* Makes the game forget what it thinks is bound, since QSSR bound its own things: the same values
 * as the game's Pro path at 0x62e7185 to 0x62e72e8. */
static void forget_bindings(uint8_t *ctx) {
  copy_inverted(ctx, 0x12250, 0x121e0, 32);
  copy_inverted(ctx, 0x12270, 0x12200, 32);
  copy_inverted(ctx, 0x1229c, 0x1222c, 4);
  for (uint32_t i = 0; i < sizeof forgotten / sizeof *forgotten; i++)
    for (uint32_t k = 0; k < forgotten[i].bytes; k++)
      FIELD(uint8_t, ctx, forgotten[i].at + k) = (uint8_t)(forgotten[i].value >> (k % 8 * 8));
}

#include "layer.h"

/* ---- space in the game's command buffer ---- */

/* free words, as the game's own wrapper at 0x43875a0 counts them */
static uint32_t space(uint8_t *commands) {
  uint64_t up = FIELD(uint64_t, commands, 0x10), down = FIELD(uint64_t, commands, 0x18);
  uint64_t held = FIELD(uint32_t, commands, 0x30);
  if (!up || up & 3 || down < up || (down - up) / 4 < held)
    return 0;
  uint64_t n = (down - up) / 4 - held;
  return n > 0xffffffff ? 0xffffffff : (uint32_t)n;
}

static uint32_t *make_space(uint8_t *commands) {
  uint32_t held = FIELD(uint32_t, commands, 0x30), want = held + QSSR_FRAME_WORDS;
  int (*grow)(uint8_t *, uint32_t, void *) = FIELD(void *, commands, 0x20);
  if (space(commands) < QSSR_FRAME_WORDS && want > held && grow)
    grow(commands, want, FIELD(void *, commands, 0x28));
  me.space = space(commands);
  return me.space < QSSR_FRAME_WORDS ? 0 : FIELD(uint32_t *, commands, 0x10);
}

/* ---- a frame ---- */

typedef struct {
  float x, y;               /* this frame's shift, as the upscaler uses it */
  float camera_x, camera_y; /* and as the camera got it */
  int32_t frame;            /* which of two frames; anything else: not known */
} jitter;

static int is_known(const jitter *j) {
  return j->frame == 0 || j->frame == 1;
}

static jitter read_jitter(uint8_t *upscaler) {
  uint8_t flags = FIELD(uint8_t, qb_thread(), -0xf0);
  int second = flags & 6 || flags & 0x20;
  int32_t i = GAME(int32_t, GTA6_FRAME_INDEX + (second ? 0x5c : 0x58));
  jitter j = {.frame = i};
  if (!is_known(&j))
    return j;
  j.x = FIELD(float, upscaler, 0x190 + 16 * i);
  j.y = FIELD(float, upscaler, 0x194 + 16 * i);
  j.camera_x = FIELD(float, upscaler, 0xc + 8 * i);
  j.camera_y = FIELD(float, upscaler, 0x10 + 8 * i);
  return j;
}

static int near_zero(float v) {
  return v <= .001f && v >= -.001f;
}

static const char *inputs_fit(uint32_t *const image[QB_IMAGES], const jitter *j) {
  if (!is_known(j))
    return "the frame index is odd";
  for (int i = 0; i < QB_IMAGES; i++)
    if (!image[i] || (uintptr_t)image[i] & 3 || image[i][3] >> 28 != 9)
      return "an image is missing or not a plain 2D one";
  /* compressed, but not when written: the picture would be read wrongly afterwards */
  if ((image[QB_IMAGE_OUTPUT][6] >> 20 & 3) == 2)
    return "the output is compressed for reading only";
  if (!(j->x <= 1 && j->x >= -1 && j->y <= 1 && j->y >= -1))
    return "the frame's shift is not usable";
  return 0;
}

/* the image this frame's picture goes into */
static uint8_t *finished(uint8_t *upscaler) {
  int second = FIELD(uint8_t, upscaler, UP_SECOND_PASS) == 1;
  return FIELD(uint8_t *, upscaler, second ? UP_OTHER : UP_PICTURE);
}

/* On a refusal only the game's own waits were added to its commands: they are harmless, and its
 * upscaler comes next. */
static const char *record(uint8_t *ctx, uint8_t *const texture[QB_IMAGES], const qb_frame *f) {
  for (int i = 0; i < QB_IMAGES; i++)
    transition(ctx, texture[i], i == QB_IMAGE_OUTPUT ? STATE_WRITE : STATE_READ);
  write_barriers(ctx);
  uint8_t *commands = ctx + CTX_COMMANDS;
  uint32_t *at = make_space(commands);
  if (!at) {
    qb.code = me.space;
    return "too little command space";
  }
  const char *why = qb_record(f, at);
  if (why)
    return why;
  qb_flush(at, QSSR_FRAME_WORDS * 4);
  FIELD(uint32_t *, commands, 0x10) = at + QSSR_FRAME_WORDS;
  forget_bindings(ctx);
  return 0;
}

static const char *draw(uint8_t *upscaler, const uint8_t *inputs, const jitter *j) {
  uint8_t *const texture[QB_IMAGES] = {
      [QB_IMAGE_OUTPUT] = finished(upscaler),
      [QB_IMAGE_COLOUR] = FIELD(uint8_t *, inputs, 0),
      [QB_IMAGE_MOTION] = FIELD(uint8_t *, inputs, 0x28),
      [QB_IMAGE_DEPTH] = FIELD(uint8_t *, inputs, 8),
  };
  uint32_t *image[QB_IMAGES];
  for (int i = 0; i < QB_IMAGES; i++)
    image[i] = descriptor(texture[i]);
  /* kept for the log, whatever comes next */
  for (int i = 0; i < QB_IMAGES; i++)
    for (int k = 0; k < 8; k++)
      qb.images[i][k] = image[i] && !((uintptr_t)image[i] & 3) ? image[i][k] : 0;
  const char *why = inputs_fit(image, j);
  if (why)
    return why;
  if (!near_zero(j->camera_x - 2 * j->x) || !near_zero(j->camera_y + 2 * j->y))
    me.odd_jitter++;
  why = layer_problem(inputs);
  if (why)
    return why;
  uint8_t *ctx = FIELD(uint8_t *, qb_thread(), -0x28);
  if (!ctx)
    return "this thread has no command context";
  qb_frame f = {
      .width = FIELD(uint32_t, upscaler, UP_SIZES),
      .height = FIELD(uint32_t, upscaler, UP_SIZES + 4),
      .jitter = {-j->x, -j->y},
      .motion_scale = {1, 1},
      .near = FIELD(float, inputs, 0x40),
      .far = FIELD(float, inputs, 0x44),
      .pre_exposure = 1,
  };
  for (int i = 0; i < QB_IMAGES; i++)
    f.images[i] = image[i];
  /* taken here: a request another thread makes from now on stays for the next frame */
  uint32_t again = __atomic_exchange_n(&qb.reset, 0, __ATOMIC_ACQ_REL);
  f.reset = again || FIELD(uint8_t, inputs, IN_RESET);
  why = qb_frame_problem(&f);
  if (!why)
    why = record(ctx, texture, &f);
  if (!why)
    draw_layer(ctx, inputs, f.jitter);
  return why;
}

/* Has the payload seen that this thread has enough stack? A new one adds itself to the list. */
static int thread_is_allowed(void) {
  uint64_t t = (uint64_t)qb_thread();
  for (int i = 0; i < GTA6_THREADS; i++) {
    uint64_t have = 0;
    if (!__atomic_compare_exchange_n(&me.who[i].thread, &have, t, 0, __ATOMIC_ACQ_REL,
                                     __ATOMIC_ACQUIRE) &&
        have != t)
      continue;
    me.who[i].stack = (uint64_t)__builtin_frame_address(0);
    return me.who[i].ok == 1;
  }
  return 0;
}

/* Which of our sizes this picture has; 0: none. Never the size wanted (me.size): the images follow
 * that only some pictures later. */
static const uint32_t *size_of(uint8_t *upscaler) {
  uint32_t w = qb.width = FIELD(uint32_t, upscaler, UP_SIZES);
  uint32_t h = qb.height = FIELD(uint32_t, upscaler, UP_SIZES + 4);
  if (upscaler == qb.game + GTA6_UPSCALER &&
      FIELD(uint32_t, upscaler, UP_SIZES + 8) == qb_size.out_w &&
      FIELD(uint32_t, upscaler, UP_SIZES + 12) == qb_size.out_h)
    for (int i = 0; i < STOCK; i++)
      if (w == drawn[i][0] && h == drawn[i][1])
        return drawn[i];
  return 0;
}

static void copy(void *to, const void *from, uint32_t bytes) {
  for (uint32_t i = 0; i < bytes; i += 8)
    FIELD(uint64_t, to, i) = FIELD(uint64_t, from, i);
}

/* What the game's upscaler does at its end (0x62ecaae to 0x62ecb95), so that the next frame, by
 * QSSR or by it, finds all as usual. */
static void finish(uint8_t *upscaler, int32_t frame, void *result) {
  if (FIELD(uint8_t, upscaler, UP_SECOND_PASS) == 1) {
    uint64_t was[3];
    copy(was, upscaler + UP_PICTURE, sizeof was);
    copy(upscaler + UP_PICTURE, upscaler + UP_OTHER, sizeof was);
    copy(upscaler + UP_OTHER, was, sizeof was);
    FIELD(uint64_t, upscaler, UP_SHOWN) = 0;
  }
  uint64_t next = FIELD(uint64_t, upscaler, UP_NEXT_SHIFT);
  FIELD(uint32_t, upscaler, UP_SHIFT + 4 * frame) =
      (uint32_t)(next % FIELD(uint32_t, upscaler, UP_NSHIFTS));
  FIELD(uint64_t, upscaler, UP_NEXT_SHIFT) = next + 1;
  /* its own earlier pictures are old by the time it runs again */
  FIELD(float, upscaler, UP_SEEN) = -1e30f;
  copy(result, upscaler + UP_PICTURE, 0x38);
}

/* After the game made its images again, its upscaler must run first: it also fills a buffer that
 * the enlargement to the screen reads. */
static uint64_t gpu_place(uint8_t *texture) {
  const uint32_t *d = descriptor(texture);
  return d ? (uint64_t)(d[1] & 0xff) << 32 | d[0] : 0;
}

static int is_known_image(uint8_t *texture, int i) {
  return texture == me.known[i] && gpu_place(texture) == me.known_at[i];
}

static int images_are_known(uint8_t *upscaler) {
  uint8_t *a = FIELD(uint8_t *, upscaler, UP_PICTURE), *b = FIELD(uint8_t *, upscaler, UP_OTHER);
  return (is_known_image(a, 0) && is_known_image(b, 1)) ||
         (is_known_image(a, 1) && is_known_image(b, 0));
}

static void remember_images(uint8_t *upscaler) {
  if (GAME(uint16_t, GTA6_RESETTING)) {
    me.remaking = 1;
  } else if (me.remaking || !images_are_known(upscaler)) {
    me.remaking = 0;
    me.made++;
  }
  me.known[0] = FIELD(uint8_t *, upscaler, UP_PICTURE);
  me.known[1] = FIELD(uint8_t *, upscaler, UP_OTHER);
  for (int i = 0; i < 2; i++)
    me.known_at[i] = gpu_place(me.known[i]);
}

/* may QSSR make this picture? If not, its earlier ones are of no use for the next */
static int is_ours(uint8_t *upscaler) {
  int allowed = thread_is_allowed();
  int fits = size_of(upscaler) != 0;
  /* The game makes its images again, maybe at the same places and with no picture meanwhile */
  if (__atomic_exchange_n(&me.anew, 0, __ATOMIC_ACQ_REL)) {
    me.run = 0;
    me.remaking = 1;
  }
  if (!allowed || !fits || GAME(uint16_t, GTA6_RESETTING) || !images_are_known(upscaler))
    me.run = 0;
  else if (me.run < SETTLED)
    me.run++;
  qb.other_size = fits || me.size == STOCK ? 0 : qb.other_size + 1;
  return qb.step == QB_READY && qb.want && fits && me.run >= SETTLED &&
         !GAME(uint8_t, GTA6_RESETTING + 1);
}

/* The finished image is shared: a menu draws over it. The game's "same picture again" then puts
 * back what its upscaler kept, and the Pro's has an image of its own. So each of QSSR's pictures is
 * copied to where the first of these looks, by the game's own copy. Every one: input 0x3e mostly
 * says before that the game will stand still, but not when it is paused in Focus. */
static const uint64_t whole_image[8] = {[3] = ~0ull, [7] = 0xffffffff}; /* 1: the image */
static int keep_picture(uint8_t *upscaler) {
  uint8_t *ctx = FIELD(uint8_t *, qb_thread(), -0x28);
  uint8_t *from = FIELD(uint8_t *, upscaler, UP_PICTURE);
  uint32_t which = FIELD(uint8_t, upscaler, UP_KEPT_WHICH) & 1;
  uint8_t *to = FIELD(uint8_t *, upscaler, UP_KEPT + 8 * which);
  const uint32_t *a = descriptor(from), *b = descriptor(to);
  /* the same format and size, or it is no plain copy */
  if (FIELD(uint32_t, upscaler, UP_KEPT_KIND) || !a || !b || (a[1] ^ b[1]) >> 20 || a[2] != b[2])
    return 0;
  uint64_t to_all[8], from_all[8];
  copy(to_all, whole_image, sizeof whole_image);
  copy(from_all, whole_image, sizeof whole_image);
  to_all[1] = FIELD(uint64_t, to, 8);
  from_all[1] = FIELD(uint64_t, from, 8);
  transition(ctx, from, STATE_COPY_FROM);
  transition(ctx, to, STATE_COPY_TO);
  GAME_FN(void (*)(uint8_t *, uint64_t *, uint64_t *), GTA6_COPY)(ctx, to_all, from_all);
  return 1;
}

static int make_picture(void *result, uint8_t *upscaler, const uint8_t *inputs) {
  jitter j = read_jitter(upscaler);
  const char *why = FIELD(uint32_t, upscaler, UP_NSHIFTS) ? draw(upscaler, inputs, &j)
                                                          : "the game's upscaler is not set up";
  if (why) {
    qb_refuse(why);
    return 0;
  }
  finish(upscaler, j.frame, result);
  me.saved = keep_picture(upscaler);
  qb.frames++;
  return 1;
}

static int is_camera_cut(uint8_t *upscaler, const uint8_t *inputs) { /* its own rule, 0x62eaedd */
  float d = FIELD(float, upscaler, UP_SEEN) - FIELD(float, inputs, IN_SEEN);
  return (d < 0 ? -d : d) > FIELD(float, upscaler, UP_SEEN_LIMIT);
}

/* The game's own upscaler, for a frame that is not QSSR's. On a base console it never enlarges the
 * picture. It would make the extra layer as large as the finished picture in images only as large
 * as the drawn one, and nothing would hand them on. So it is told that there is no layer, and that
 * is made like the Pro's, as after QSSR. */
static void *make_own(void *result, uint8_t *upscaler, const uint8_t *inputs) {
  uint64_t changed[IN_SIZE / 8], for_layer[IN_SIZE / 8];
  uint8_t *ctx = FIELD(uint8_t *, qb_thread(), -0x28);
  jitter j = read_jitter(upscaler);
  const uint32_t *ours = size_of(upscaler);
  if (ours) {
    if (!me.kept_from) {
      me.kept = FIELD(uint32_t, upscaler, UP_SHARPNESS);
      me.kept_from = 1 + FIELD(uint32_t, upscaler, UP_SHARPNESS_FROM);
    }
    /* it sets the textures to this when it runs, and that stays */
    FIELD(uint32_t, upscaler, UP_SHARPNESS) = ours[3];
    FIELD(uint32_t, upscaler, UP_SHARPNESS_FROM) = 2;
  } else if (me.size == STOCK && me.kept_from && upscaler == qb.game + GTA6_UPSCALER) {
    FIELD(uint32_t, upscaler, UP_SHARPNESS) = me.kept;
    FIELD(uint32_t, upscaler, UP_SHARPNESS_FROM) = me.kept_from - 1;
    me.kept_from = 0;
  }
  /* for the layer: a cut starts it afresh too */
  copy(for_layer, inputs, IN_SIZE);
  if (is_camera_cut(upscaler, inputs))
    FIELD(uint8_t, for_layer, IN_RESET) = 1;
  if (WITHOUT_LAYER || !ours || !ctx || !is_known(&j) || !is_enlarged() ||
      FIELD(uint8_t, inputs, IN_LAYER) != 1 || layer_problem((const uint8_t *)for_layer))
    return me.execute(result, upscaler, inputs);
  copy(changed, inputs, IN_SIZE);
  FIELD(uint8_t, changed, IN_LAYER) = 0;
  me.execute(result, upscaler, (const uint8_t *)changed);
  draw_layer(ctx, (const uint8_t *)for_layer, (const float[2]){-j.x, -j.y});
  me.own_layers++;
  return result;
}

/* in the place of the upscaler's "make the picture" */
void *gta6_execute(void *result, uint8_t *upscaler, const uint8_t *inputs) {
  qb.pictures++;
  me.flags =
      1u << 16 | (uint32_t)FIELD(uint8_t, inputs, IN_LAYER) << 8 | FIELD(uint8_t, inputs, IN_3E);
  int drawn = 0, ours = is_ours(upscaler);
  /* No layer or new images: what the layer kept is old, so the next one takes nothing from it. The
   * game's upscalers do so without a layer (0x62eb280, and the Pro's 0x62e73cd). */
  if (FIELD(uint8_t, inputs, IN_LAYER) != 1 || me.remaking || !images_are_known(upscaler))
    me.last_bits[0] = me.last_bits[1] = -1;
  if (ours && !__atomic_exchange_n(&me.busy, 1, __ATOMIC_ACQUIRE)) {
    drawn = make_picture(result, upscaler, inputs);
    __atomic_store_n(&me.busy, 0, __ATOMIC_RELEASE);
  }
  qb.drawing = me.alone = drawn;
  if (drawn)
    return result;
  qb.reset = 1;
  void *made = make_own(result, upscaler, inputs);
  remember_images(upscaler);
  return made;
}

/* In the place of the upscaler's "last frame's picture", which the game draws with before it makes
 * the next. Its own is a copy that its upscaler makes, so that would stand still. The Pro's answers
 * with the finished image. */
void *gta6_last(uint8_t *upscaler) {
  uint8_t *texture = me.alone ? FIELD(uint8_t *, upscaler, UP_PICTURE) : 0;
  uint8_t *resource = texture ? FIELD(uint8_t *, texture, 8) : 0;
  uint8_t *view = resource ? FIELD(uint8_t *, resource, 0x28) : 0;
  return view ? view : me.last(upscaler);
}

/* In the place of the upscaler's "the same picture again", for when the game stands still (say, the
 * map opens). It puts back the kept picture: its own, or the one from keep_picture. With neither,
 * nothing is better than an old one. */
void gta6_again(uint8_t *upscaler) {
  me.asked_again++;
  if (!me.alone || me.saved)
    me.again(upscaler);
  else
    me.not_saved++;
}

/* In the place of the upscaler's "set the scales": drawn and finished size as parts of 4K. */
void gta6_scales(uint8_t *upscaler) {
  FIELD(uint32_t, upscaler, UP_SCALES) = drawn[me.size][2];
  FIELD(uint32_t, upscaler, UP_SCALES + 4) = me.size == STOCK ? drawn[STOCK][2] : 0x3f800000;
}

/* The game makes all its images again when the first of two bytes is 1: that is how its own
 * settings change the size. Others saw a freeze after about 18 of these, so there are at most
 * GTA6_MOST_CHANGES, and pressing on to a further size counts once. */
static void follow_size(void) {
  enum { GAP = 120, SURE = 40 }; /* pictures between two changes, and after the last press */
  uint32_t size = qb.size;
  if (size != me.asked) {
    me.asked = size;
    me.asked_at = qb.pictures;
  }
  if (qb.step != QB_READY || size == me.size || size >= GTA6_NSIZES ||
      qb.size_changes >= GTA6_MOST_CHANGES || GAME(uint8_t, GTA6_READY) != 1 ||
      GAME(uint16_t, GTA6_RESETTING) || (qb.size_changes && qb.pictures - me.changed_at < GAP) ||
      qb.pictures - me.asked_at < SURE)
    return;
  me.size = size;
  qb.size_changes++;
  me.anew = 1;
  me.changed_at = qb.pictures;
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  GAME(uint8_t, GTA6_RESETTING) = 1;
}

int gta6_pad_read(int handle, void *data) {
  int result = qb.pad_read(handle, data);
  qb.pad_reads++;
  if (qb_switch_pressed(handle, result, data))
    qb_flip();
  follow_size();
  return result;
}
