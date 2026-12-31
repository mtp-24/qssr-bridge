/* The game's extra layer (its "TAA2" step), inside the game. The base console's upscaler draws it
 * itself; on a Pro it is done with steps of the game's own after PSSR, and those are called here
 * after QSSR, in the Pro's order (0x62e7185 to 0x62e79e2). Part of agent.c, whose helpers it uses.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

enum {
  /* the upscaler's inputs */
  IN_LAYER = 0x60, /* 1: there is a layer, as in every normal frame */
  IN_LAYER_COLOUR = 0x68,
  IN_LAYER_OUT = 0x70, /* two images the game reads the layer from, and views to write them */
  IN_LAYER_OUT_VIEW = 0x78,
  IN_LAYER_OTHER = 0x80,
  IN_LAYER_OUT2 = 0x88,
  IN_LAYER_OUT2_VIEW = 0x90,
  IN_LAYER_THIRD = 0x98,
  IN_LAYER_MASK = 0xa0,
  /* the layer's images and numbers, from GTA6_LAYER on */
  LAYER_W = 0,
  LAYER_H = 4,
  LAYER_OUT_W = 8,
  LAYER_OUT_H = 0xc,
  LAYER_SHADER = 0x10,
  LAYER_TECHNIQUE = 0x18,
  LAYER_SLOT_A = 0x1a,
  LAYER_SLOT_B = 0x24,
  LAYER_SLOT_NUMBERS = 0x2e,
  LAYER_HISTORY = 0x38,
  LAYER_HISTORY2 = 0x48,
  LAYER_MADE = 0x58, /* only if the picture is enlarged: the layer's result, twice image and view */
  LAYER_MADE2 = 0x68,
  /* its steps */
  STEP_KEEP = 1, /* for the next frame */
  STEP_MAKE = 3,
  NUMBERS_SIZE = 0xd0,
  /* the command context's drawing states, and what the GPU was last told (its shadow) */
  CTX_READS = 0x40,
  CTX_CHANGED = 0x123b0,
  CTX_TECHNIQUE = 0x125d8,
};
#define LAYER(type, off) GAME(type, GTA6_LAYER + (off))

/* The layer's own images are as large as the drawn picture. The rest of the game reads two as large
 * as the finished one, so when it is larger one more draw enlarges them. */
static int is_enlarged(void) {
  return GAME(uint32_t, GTA6_DRAWN_SIZE) != GAME(uint32_t, GTA6_OUTPUT_SIZE) ||
         GAME(uint32_t, GTA6_DRAWN_SIZE + 4) != GAME(uint32_t, GTA6_OUTPUT_SIZE + 4);
}

static int has_view(uint8_t *texture) {
  uint8_t *resource = texture ? FIELD(uint8_t *, texture, 8) : 0;
  return resource && FIELD(uint8_t *, resource, 0x28);
}

static int is_resource(uint8_t *r) {
  uint8_t *view = r ? FIELD(uint8_t *, r, 0x28) : 0;
  return view && FIELD(uint8_t *, view, 8);
}

/* can the results be handed on? */
static int can_hand_on(const uint8_t *inputs) {
  return has_view(LAYER(uint8_t *, LAYER_MADE)) && has_view(LAYER(uint8_t *, LAYER_MADE2)) &&
         LAYER(uint8_t *, LAYER_SHADER) && has_view(FIELD(uint8_t *, inputs, IN_LAYER_OUT)) &&
         has_view(FIELD(uint8_t *, inputs, IN_LAYER_OUT2));
}

/* All the steps need is looked at before anything is recorded: 0 = fine. */
static const char *layer_problem(const uint8_t *inputs) {
  if (WITHOUT_LAYER || FIELD(uint8_t, inputs, IN_LAYER) != 1)
    return 0;
  int good = LAYER(uint8_t *, LAYER_SHADER) && LAYER(uint16_t, LAYER_SLOT_NUMBERS) &&
             LAYER(uint32_t, LAYER_W) && LAYER(uint32_t, LAYER_H) &&
             GAME(uint32_t, GTA6_LAYER_NUMBERS + 0x5c) == 3 &&
             has_view(LAYER(uint8_t *, LAYER_HISTORY)) &&
             has_view(LAYER(uint8_t *, LAYER_HISTORY2)) && LAYER(uint8_t *, LAYER_HISTORY + 8) &&
             LAYER(uint8_t *, LAYER_HISTORY2 + 8) &&
             is_resource(FIELD(uint8_t *, inputs, IN_LAYER_COLOUR)) &&
             is_resource(FIELD(uint8_t *, inputs, IN_LAYER_OTHER)) &&
             FIELD(uint8_t *, inputs, IN_LAYER_THIRD);
  if (good && FIELD(uint8_t, inputs, IN_RESET))
    good = is_resource(GAME(uint8_t *, GTA6_EMPTY_IMAGE));
  if (good && is_enlarged())
    good = can_hand_on(inputs) && LAYER(uint8_t *, LAYER_MADE + 8) &&
           LAYER(uint8_t *, LAYER_MADE2 + 8);
  else if (good)
    good = LAYER(uint32_t, LAYER_OUT_W) && LAYER(uint32_t, LAYER_OUT_H) &&
           has_view(FIELD(uint8_t *, inputs, IN_LAYER_OUT)) &&
           has_view(FIELD(uint8_t *, inputs, IN_LAYER_OUT2)) &&
           FIELD(uint8_t *, inputs, IN_LAYER_OUT_VIEW) &&
           FIELD(uint8_t *, inputs, IN_LAYER_OUT2_VIEW);
  return good ? 0 : "the game's extra layer is not set up";
}

/* the number of the only bit that is set; none or several: -1 */
static int32_t only_bit(uint32_t v) {
  return v && !(v & (v - 1)) ? __builtin_ctz(v) : -1;
}

static void put_size(float *to, uint32_t w, uint32_t h) {
  to[0] = (float)w, to[1] = (float)h;
  to[2] = 1 / to[0], to[3] = 1 / to[1];
}

/* the shader's numbers: the game's own block for the Pro, with this frame's values */
static void give_numbers(uint8_t *ctx, const uint8_t *inputs, const float shift[2]) {
  union {
    uint64_t words[NUMBERS_SIZE / 8];
    uint32_t u[NUMBERS_SIZE / 4];
    int32_t i[NUMBERS_SIZE / 4];
    float f[NUMBERS_SIZE / 4];
  } n;
  for (int i = 0; i < NUMBERS_SIZE / 8; i++)
    n.words[i] = GAME(uint64_t, GTA6_LAYER_NUMBERS + 8 * i);
  put_size(n.f, GAME(uint32_t, GTA6_UPSCALER + UP_SIZES),
           GAME(uint32_t, GTA6_UPSCALER + UP_SIZES + 4));
  put_size(n.f + 0x20 / 4, qb_size.out_w, qb_size.out_h);
  n.f[0x40 / 4] = shift[0];
  n.f[0x44 / 4] = shift[1];
  n.u[0x48 / 4] = FIELD(uint8_t, inputs, IN_LAYER);
  n.u[0x60 / 4] = FIELD(uint8_t, inputs, IN_3E);
  uint32_t mask = FIELD(uint32_t, inputs, IN_LAYER_MASK);
  for (int k = 0; k < 2; k++) {
    int32_t bit = only_bit(mask >> 4 * k & 0xf);
    n.i[0x4c / 4 + k] = bit;
    n.f[0x54 / 4 + k] = bit == me.last_bits[k] ? .9f : 0;
    me.last_bits[k] = bit;
  }
  uint32_t slot = LAYER(uint16_t, LAYER_SLOT_NUMBERS);
  uint8_t *at = GAME_FN(uint8_t *(*)(uint8_t *, uint32_t, const void *, uint64_t),
                        GTA6_GIVE_NUMBERS)(ctx, slot, &n, NUMBERS_SIZE);
  GAME_FN(void (*)(uint8_t *, uint64_t, uint8_t *), GTA6_NOTE_NUMBERS)(ctx, slot >> 2, at);
  FIELD(uint16_t, ctx, 0x7080 + 2 * (slot >> 2)) = 0;
}

static void let_read(uint8_t *ctx, uint8_t *texture, uint32_t slot) {
  uint8_t *view = FIELD(uint8_t *, FIELD(uint8_t *, texture, 8), 0x28);
  uint32_t i = slot >> 2;
  transition(ctx, texture, STATE_READ);
  if (!slot || FIELD(uint8_t *, ctx, CTX_READS + 8 * i) == view)
    return;
  FIELD(uint8_t *, ctx, CTX_READS + 8 * i) = view;
  FIELD(uint64_t, ctx, 0x20) |= 1ull << (slot & 3);
  GAME_FN(void (*)(uint8_t *, uint64_t, uint8_t *), GTA6_NOTE_READ)(ctx, i, 0);
  FIELD(uint16_t, ctx, 0x6200 + 2 * i) = 0;
}

/* One drawing state of 1, 2 or 4 bytes. `bit` says whether it differs from its shadow. */
static uint32_t state_of(uint8_t *ctx, uint32_t at, int bytes) {
  return bytes == 1   ? FIELD(uint8_t, ctx, at)
         : bytes == 2 ? FIELD(uint16_t, ctx, at)
                      : FIELD(uint32_t, ctx, at);
}
static void set_state(uint8_t *ctx, uint32_t at, int bytes, uint32_t shadow, int bit, uint32_t v) {
  if (state_of(ctx, at, bytes) == v)
    return;
  if (bytes == 1)
    FIELD(uint8_t, ctx, at) = (uint8_t)v;
  else if (bytes == 2)
    FIELD(uint16_t, ctx, at) = (uint16_t)v;
  else
    FIELD(uint32_t, ctx, at) = v;
  uint64_t changed = FIELD(uint64_t, ctx, CTX_CHANGED) & ~(1ull << bit);
  if (state_of(ctx, shadow, bytes) != v)
    changed |= 1ull << bit;
  FIELD(uint64_t, ctx, CTX_CHANGED) = changed;
}
static void set_blend(uint8_t *ctx, uint32_t v) {
  if (FIELD(uint16_t, ctx, 0x12228) == v)
    return;
  FIELD(uint16_t, ctx, 0x12228) = (uint16_t)v;
  FIELD(uint64_t, ctx, CTX_CHANGED) |= 1ull << 21;
}

/* Draws the results into the two images the rest of the game reads (0x62e74aa to 0x62e79b6). The
 * Pro then looks whether its commands should be sent; the game's next step does that too. */
static void hand_on(uint8_t *ctx, const uint8_t *inputs) {
  let_read(ctx, LAYER(uint8_t *, LAYER_MADE), LAYER(uint16_t, LAYER_SLOT_A));
  let_read(ctx, LAYER(uint8_t *, LAYER_MADE2), LAYER(uint16_t, LAYER_SLOT_B));
  uint8_t *targets[2] = {FIELD(uint8_t *, inputs, IN_LAYER_OUT),
                         FIELD(uint8_t *, inputs, IN_LAYER_OUT2)};
  GAME_FN(void (*)(uint8_t *, uint32_t, uint8_t **, uint32_t), GTA6_SET_TARGETS)
  (ctx, 2, targets, 1);
  GAME_FN(void (*)(uint8_t *, uint8_t *, uint32_t, uint32_t), GTA6_SET_DEPTH)(ctx, 0, 1, 0);
  FIELD(uint8_t, ctx, 0x1222c) = 1;
  FIELD(uint64_t, ctx, CTX_CHANGED) |= 1ull << 22;
  FIELD(uint8_t, ctx, CTX_TRACKING) = 1;
  GAME_FN(void (*)(uint8_t *, uint8_t *, uint32_t, uint32_t), GTA6_SET_TECHNIQUE)
  (LAYER(uint8_t *, LAYER_SHADER), ctx, LAYER(uint8_t, LAYER_TECHNIQUE), 4);
  set_state(ctx, 0x1221c, 1, 0x1228c, 19, GAME(uint8_t, GTA6_PLAIN_RASTER));
  set_blend(ctx, GAME(uint16_t, GTA6_PLAIN_BLEND));
  set_state(ctx, 0x1221e, 2, 0x1228e, 20, GAME(uint16_t, GTA6_PLAIN_DEPTH));
  set_state(ctx, 0x1222d, 1, 0x1229d, 18, 4);
  if (FIELD(uint64_t, ctx, 0x121d0)) {
    FIELD(uint64_t, ctx, 0x121d0) = 0;
    FIELD(uint64_t, ctx, CTX_CHANGED) |= 1ull << 23;
  }
  if (FIELD(uint32_t, ctx, 0x123c0)) {
    clear_256(ctx, 0x122b0);
    clear_256(ctx, 0x123c8);
    FIELD(uint64_t, ctx, CTX_CHANGED) |= 1ull << 29;
  }
  FIELD(uint32_t, ctx, 0x123c0) = 0;
  GAME_FN(void (*)(uint8_t *, uint32_t, uint32_t), GTA6_DRAW)(ctx, 3, 0);
  /* the states the technique changed go back to what they were */
  uint8_t *technique = FIELD(uint8_t *, ctx, CTX_TECHNIQUE);
  uint8_t changed = technique ? FIELD(uint8_t, technique, 0xa) : 0;
  if (changed & 1)
    set_state(ctx, 0x1221c, 1, 0x1228c, 19, FIELD(uint8_t, ctx, 0x125e0));
  if (changed & 2)
    set_state(ctx, 0x1221e, 2, 0x1228e, 20, FIELD(uint16_t, ctx, 0x125e2));
  if (changed & 8)
    set_state(ctx, 0x12218, 4, 0x12288, 25, FIELD(uint32_t, ctx, 0x125e8));
  if (changed & 4)
    set_blend(ctx, FIELD(uint16_t, ctx, 0x125e4));
  FIELD(uint8_t *, ctx, CTX_TECHNIQUE) = 0;
  if (FIELD(uint8_t, ctx, 0x1222c) == 1)
    FIELD(uint8_t, ctx, 0x1222c) = 0;
}

static void layer_step(int step, uint32_t w, uint32_t h) {
  GAME_FN(void (*)(int, uint32_t, uint32_t), GTA6_LAYER_STEP)(step, w, h);
}

/* After the picture; after QSSR's, the game must have forgotten what was bound first. `shift` is
 * the frame's, as QSSR gets it. */
static void draw_layer(uint8_t *ctx, const uint8_t *inputs, const float shift[2]) {
  if (WITHOUT_LAYER || FIELD(uint8_t, inputs, IN_LAYER) != 1)
    return;
  uint32_t w = LAYER(uint32_t, LAYER_W), h = LAYER(uint32_t, LAYER_H);
  give_numbers(ctx, inputs, shift);
  GAME_FN(void (*)(const uint8_t *), GTA6_LAYER_BIND)(inputs);
  if (is_enlarged()) {
    layer_step(STEP_MAKE, w, h);
    hand_on(ctx, inputs);
  } else {
    layer_step(STEP_MAKE, LAYER(uint32_t, LAYER_OUT_W), LAYER(uint32_t, LAYER_OUT_H));
  }
  if (FIELD(uint8_t, inputs, IN_3E))
    return; /* the caller makes the layer again, from the kept one */
  GAME_FN(void (*)(const uint8_t *), GTA6_LAYER_BIND_KEEP)(inputs);
  layer_step(STEP_KEEP, w, h);
}
