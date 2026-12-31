/* Made-up frames, as each game would hand them to its upscaler, and a pretend GTA 6 around them.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../games/ff7_rebirth/build_01.080.h"
#include "../../games/gta6/build_01.002.001.h"
#include "console_libs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

enum { WORDS = 0x20000, FORMAT_COLOUR = 71, FORMAT_DEPTH = 22, FORMAT_MOTION = 29 };

static void *fixed(uint64_t at, uint64_t size, int protection) {
  void *p = mmap((void *)at, size, protection, MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
  if (p == MAP_FAILED)
    perror("mmap"), exit(2);
  return p;
}
/* output, colour, motion, depth, and GTA 6's second output */
static uint32_t images[7][8] __attribute__((aligned(32)));
static void make_images(uint32_t w, uint32_t h, uint32_t out_w, uint32_t out_h) {
  console_image(images[0], 0x5000000000, out_w, out_h, FORMAT_COLOUR);
  console_image(images[1], 0x5010000000, w, h, FORMAT_COLOUR);
  console_image(images[2], 0x5020000000, w, h, FORMAT_MOTION);
  console_image(images[3], 0x5030000000, w, h, FORMAT_DEPTH);
  console_image(images[4], 0x5040000000, out_w, out_h, FORMAT_COLOUR);
  console_image(images[5], 0x5050000000, out_w, out_h, FORMAT_COLOUR); /* a game's own copies */
  console_image(images[6], 0x5060000000, out_w, out_h, FORMAT_COLOUR);
}

/* ---- FF7 Rebirth: Sony's PSSR 1 parameter block ---- */

typedef struct {
  uint32_t w, h;
  float jx, jy;
  int reset;
} ff7r_scene;
static const ff7r_scene ff7r_scenes[] = {
    {1920, 1080, .25f, -.25f, 1}, {1920, 1080, -.125f, .375f, 0}, {1870, 1052, .5f, .5f, 0},
    {1552, 872, -.5f, .1f, 1},    {1536, 864, 0, 0, 0},
};
static uint8_t *ff7r_block(const ff7r_scene *s) {
  static uint8_t b[0x200];
  memset(b, 0, sizeof b);
  make_images(s->w, s->h, 3840, 2160);
  const void *at[] = {images[0], images[1], images[2]};
  memcpy(b, at, 24);
  at[0] = images[3];
  memcpy(b + 0x20, at, 8);
  const float numbers[] = {s->jx, s->jy, (float)s->w, -(float)s->h, .01f, -.02f};
  const float near_far[] = {.1f, __builtin_inff()};
  memcpy(b + 0xe8, near_far, 8);
  memcpy(b + 0xf0, s, 8);
  memcpy(b + 0xf8, numbers, sizeof numbers);
  b[0x114] = (uint8_t)s->reset;
  return b;
}

/* the two numbers the pre-exposure comes from, and what it must be; also when they are no use */
static const float exposures[][3] = {{1, 25, 12}, {0, 0, 1}, {2, 25, 24}, {1, 0, 1}, {1, -3, 1}};
static float set_exposure(uint8_t *block, unsigned scene) {
  const float *e = exposures[scene % 5];
  memcpy(block + 0x64, e, 8);
  return e[2];
}

/* ---- GTA 6: the program's memory, with the functions our code calls ---- */

enum { CTX_SIZE = 0x50000, PROGRAM_SIZE = 0xe7c8000 };
static uint8_t *program, *ctx;
static uint32_t *commands;
static uint64_t thread_block[0x300]; /* games keep their own things below the pointer */
/* the five images above, then the layer's: kept two, made two, handed on two, other inputs */
enum {
  IMAGES = 5,
  KEPT = 5,
  MADE = 7,
  HANDED = 9,
  LAYER_IN = 11,
  SAVED = 14, /* what the game's upscaler keeps, twice */
  TEXTURES = 16,
  LAYER_VIEW = 0x40, /* a view to write each, behind the plain one */
};
static uint8_t textures[TEXTURES][0x40], resources[TEXTURES][0x40], views[TEXTURES][0x80];
static uint8_t inputs[0xb0], result[0x38];
static uint8_t own_last[0x40]; /* what the game's upscaler keeps of its last frame */
static volatile long base_runs;
static volatile int layer_told; /* its input "there is an extra layer" */
static struct {
  int kind;
  uint64_t a, b;
} calls[4096];
static int ncalls, can_grow = 1;
static void note(int kind, uint64_t a, uint64_t b) {
  if (ncalls < 4096)
    calls[ncalls].kind = kind, calls[ncalls].a = a, calls[ncalls++].b = b;
}
static void on_transition(uint8_t *c, uint32_t zero, uint8_t *r, uint64_t range, uint32_t state) {
  uint32_t i = (uint32_t)((r - resources[0]) / 0x40), n;
  if (c != ctx || zero != (state == 0x99) || range != (0x700000000ull | i) || !ctx[0x12124])
    puts("FAIL transition called wrongly"), exit(3);
  note(1, i, state);
  memcpy(&n, ctx + 0x1e690, 4);
  *(uint32_t *)(ctx + 0x12690 + n * 0x18) = (i & 1) << 30 | 5;
  *(uint32_t *)(ctx + 0x1e690) = n + 1;
}
static int by_first_word(const void *a, const void *b) {
  uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
  return x < y ? -1 : x > y;
}
static void on_sort(uint8_t *a, uint8_t *end, uint64_t n) {
  if (end != a + n * 0x18)
    puts("FAIL sort called wrongly"), exit(3);
  note(2, n, 0);
  qsort(a, n, 0x18, by_first_word);
}
static void on_barriers(uint8_t *cb, uint8_t *entries, uint32_t n) {
  if (cb != ctx + 0x12610)
    puts("FAIL barriers called wrongly"), exit(3);
  for (uint32_t i = 1; i < n; i++)
    if (*(uint32_t *)(entries + i * 0x18) >> 30 != *(uint32_t *)entries >> 30)
      puts("FAIL barriers of two kinds together"), exit(3);
  note(3, n, *(uint32_t *)entries >> 30);
  uint32_t **up = (uint32_t **)(cb + 0x10);
  *(*up)++ = 0xffff1000; /* the game writes something here */
}
static int on_grow(uint8_t *cb, uint32_t words, void *user) {
  note(4, words, user == ctx);
  if (can_grow) {
    *(uint32_t **)(cb + 0x10) = commands;
    *(uint32_t **)(cb + 0x18) = commands + WORDS;
  }
  return can_grow;
}
static void *on_execute(void *r, uint8_t *upscaler, const uint8_t *in) {
  note(5, (uint64_t)(upscaler - program), in == inputs);
  base_runs++;
  layer_told = in[0x60];
  *(float *)(upscaler + 0xa0) = *(const float *)(in + 0x48);
  uint64_t set[3];
  if (upscaler[0x98] == 1) {
    memcpy(set, upscaler + 0x58, 24);
    memcpy(upscaler + 0x58, upscaler + 0x70, 24);
    memcpy(upscaler + 0x70, set, 24);
    memset(upscaler + 0x88, 0, 8);
  }
  uint64_t *next = (uint64_t *)(upscaler + 0x1c8);
  int32_t i = *(int32_t *)(program + GTA6_FRAME_INDEX + 0x58);
  *(uint32_t *)(upscaler + 0x1b4 + 4 * i) = (uint32_t)((*next)++ % *(uint32_t *)(upscaler + 0x1c0));
  memcpy(r, upscaler + 0x58, 0x38);
  return r;
}
static uint8_t *on_last(uint8_t *upscaler) {
  return upscaler == program + GTA6_UPSCALER ? own_last : 0;
}
static long again_runs;
static int put_back; /* the image it takes */
static void on_again(uint8_t *upscaler) {
  put_back = SAVED + upscaler[0x1d1];
  again_runs += upscaler == program + GTA6_UPSCALER;
}
/* the game's copy of a whole image, called as the game calls it */
static int copied_to, copied_from;
static void on_copy(uint8_t *c, const uint8_t *to, const uint8_t *from) {
  const uint8_t *side[2] = {to, from};
  int which[2];
  for (int i = 0; i < 2; i++) {
    uint64_t v[7];
    memcpy(v, side[i], sizeof v);
    which[i] = (int)((uint8_t *)v[1] - resources[0]) / 0x40;
    if (c != ctx || (uint32_t)v[0] || v[2] || v[3] != ~0ull || v[4] || v[5] || v[6] ||
        *(const uint32_t *)(side[i] + 0x38) != ~0u)
      puts("FAIL copy called wrongly"), exit(3);
  }
  copied_to = which[0], copied_from = which[1];
  note(6, (uint64_t)copied_to, (uint64_t)copied_from);
}
static void jump(uint32_t at, void *to) {
  uint8_t *p = program + at;
  p[0] = 0x48, p[1] = 0xb8, memcpy(p + 2, &to, 8), p[10] = 0xff, p[11] = 0xe0;
}
/* ---- the extra layer's functions: what they are called with goes into a list ---- */
enum {
  L_NUMBERS = 10,
  L_NOTE_NUMBERS,
  L_BIND,
  L_STEP,
  L_KEEP,
  L_NOTE_READ,
  L_TARGETS,
  L_DEPTH,
  L_TECHNIQUE,
  L_DRAW,
};
static float numbers[0xd0 / 4];
static uint8_t layer_shader[8], technique[0x10];
static void *targets_seen[2];
static uint32_t drawn_states[4];
static uint8_t *on_numbers(uint8_t *c, uint32_t slot, const void *from, uint64_t size) {
  if (c != ctx || size != sizeof numbers)
    puts("FAIL the layer's numbers given wrongly"), exit(3);
  memcpy(numbers, from, size);
  note(L_NUMBERS, slot, 0);
  return (uint8_t *)numbers;
}
static void on_note_numbers(uint8_t *c, uint64_t slot, void *at) {
  note(L_NOTE_NUMBERS, slot, c == ctx && at == numbers);
}
static void on_bind(const uint8_t *in) {
  note(L_BIND, in == inputs, in[0x3d]);
}
static void on_step(int step, uint32_t w, uint32_t h) {
  note(L_STEP, (uint64_t)step, (uint64_t)w << 32 | h);
}
static void on_keep(const uint8_t *in) {
  note(L_KEEP, in == inputs, 0);
}
static void on_note_read(uint8_t *c, uint64_t slot, void *none) {
  note(L_NOTE_READ, slot, c == ctx && !none);
}
static void on_targets(uint8_t *c, uint32_t n, void **t, uint32_t also_view) {
  memcpy(targets_seen, t, sizeof targets_seen);
  note(L_TARGETS, n, c == ctx && also_view == 1);
}
static void on_depth(uint8_t *c, void *texture, uint32_t also_view, uint32_t zero) {
  note(L_DEPTH, (uint64_t)texture, c == ctx && also_view == 1 && !zero);
}
/* changes all four states it may, and keeps the old ones, as the game's does */
static void on_technique(uint8_t *shader, uint8_t *c, uint32_t which, uint32_t pass) {
  note(L_TECHNIQUE, which, shader == layer_shader && c == ctx && pass == 4 && c[0x1222c] == 1);
  *(void **)(c + 0x125d8) = technique;
  technique[0xa] = 0xf;
  c[0x125e0] = c[0x1221c], c[0x1221c] = 0x51;
  *(uint16_t *)(c + 0x125e2) = *(uint16_t *)(c + 0x1221e), *(uint16_t *)(c + 0x1221e) = 0x5252;
  *(uint32_t *)(c + 0x125e8) = *(uint32_t *)(c + 0x12218), *(uint32_t *)(c + 0x12218) = 0x53;
  *(uint16_t *)(c + 0x125e4) = *(uint16_t *)(c + 0x12228), *(uint16_t *)(c + 0x12228) = 0x5454;
}
static void on_draw(uint8_t *c, uint32_t points, uint32_t zero) {
  drawn_states[0] = c[0x1221c], drawn_states[1] = *(uint16_t *)(c + 0x12228);
  drawn_states[2] = *(uint16_t *)(c + 0x1221e), drawn_states[3] = c[0x1222d];
  note(L_DRAW, points, c == ctx && !zero && !*(uint64_t *)(c + 0x121d0) && c[0x1222c] == 1);
}
static void layer_open(void) {
  jump(GTA6_GIVE_NUMBERS, on_numbers);
  jump(GTA6_NOTE_NUMBERS, on_note_numbers);
  jump(GTA6_LAYER_BIND, on_bind);
  jump(GTA6_LAYER_STEP, on_step);
  jump(GTA6_LAYER_BIND_KEEP, on_keep);
  jump(GTA6_NOTE_READ, on_note_read);
  jump(GTA6_SET_TARGETS, on_targets);
  jump(GTA6_SET_DEPTH, on_depth);
  jump(GTA6_SET_TECHNIQUE, on_technique);
  jump(GTA6_DRAW, on_draw);
  uint8_t *l = program + GTA6_LAYER;
  *(void **)(l + 0x10) = layer_shader;
  l[0x18] = 9;
  for (int i = 0; i < 14; i++)
    *(uint16_t *)(l + 0x1a + 2 * i) = (uint16_t)(0x41 + 5 * i);
  for (int i = 0; i < 4; i++) {
    *(void **)(l + 0x38 + 16 * i) = textures[KEPT + i];
    *(void **)(l + 0x40 + 16 * i) = views[KEPT + i] + LAYER_VIEW;
  }
  *(uint32_t *)(program + GTA6_LAYER_NUMBERS + 0x5c) = 3;
  *(float *)(program + GTA6_LAYER_NUMBERS + 0x90) = .9f;
  *(void **)(program + GTA6_EMPTY_IMAGE) = resources[LAYER_IN];
  program[GTA6_PLAIN_RASTER] = 0x21;
  *(uint16_t *)(program + GTA6_PLAIN_BLEND) = 0x2222;
  *(uint16_t *)(program + GTA6_PLAIN_DEPTH) = 0x2323;
}
static void layer_frame(uint32_t w, uint32_t h, uint32_t out_w, uint32_t out_h) {
  uint32_t sizes[4] = {w, h, out_w, out_h};
  memcpy(program + GTA6_LAYER, sizes, 16);
  memcpy(program + GTA6_DRAWN_SIZE, sizes, 8);
  memcpy(program + GTA6_OUTPUT_SIZE, sizes + 2, 8);
  inputs[0x60] = 1;
  void *at[] = {resources[LAYER_IN],     textures[HANDED],     views[HANDED] + LAYER_VIEW,
                resources[LAYER_IN + 1], textures[HANDED + 1], views[HANDED + 1] + LAYER_VIEW,
                resources[LAYER_IN + 2]};
  memcpy(inputs + 0x68, at, sizeof at);
  *(uint32_t *)(inputs + 0xa0) = 0x24; /* one bit in each half */
}

static void set_pointer(uint32_t at, uint32_t to) {
  *(uint8_t **)(program + at) = program + to;
}
static uint8_t *thread_pointer(void) {
  return (uint8_t *)(thread_block + 0x280);
}
static void gta6_open(void) {
  if (!program) {
    program = fixed(0x300000000000, PROGRAM_SIZE, 7);
    ctx = fixed(0x310000000000, CTX_SIZE, 3);
    commands = fixed(0x320000000000, WORDS * 4, 3);
  }
  jump(GTA6_TRANSITION, on_transition);
  jump(GTA6_SORT, on_sort);
  jump(GTA6_BARRIERS, on_barriers);
  jump(GTA6_EXECUTE, on_execute);
  jump(GTA6_LAST, on_last);
  jump(GTA6_AGAIN, on_again);
  jump(GTA6_COPY, on_copy);
  layer_open();
  set_pointer(GTA6_UPSCALER_VT_EXECUTE, GTA6_EXECUTE);
  set_pointer(GTA6_UPSCALER_VT_LAST, GTA6_LAST);
  set_pointer(GTA6_UPSCALER_VT_AGAIN, GTA6_AGAIN);
  set_pointer(GTA6_UPSCALER, GTA6_UPSCALER_VT);
  set_pointer(GTA6_UPSCALER_IN_USE, GTA6_UPSCALER);
  *(uint32_t *)(program + GTA6_UPSCALER + 8) = 6;
  *(uint32_t *)(program + GTA6_UPSCALER + 0x1c0) = 8;
  void *const sets[6] = {textures[0], views[0], own_last, textures[4], views[4], own_last + 8};
  memcpy(program + GTA6_UPSCALER + 0x58, sets, sizeof sets);
  *(void **)(program + GTA6_UPSCALER + 0x278) = textures[SAVED];
  *(void **)(program + GTA6_UPSCALER + 0x280) = textures[SAVED + 1];
  program[GTA6_UPSCALER + 0x1d1] = 1; /* it fills the first one and looks at the second */
  *(uint16_t *)(program + GTA6_TRACKED) = 100;
  program[GTA6_READY] = 1;
  *(uint8_t **)(thread_pointer() - 0x28) = ctx;
  for (int i = 0; i < TEXTURES; i++) {
    *(void **)(textures[i] + 8) = resources[i];
    *(uint32_t *)(textures[i] + 0x18) = (uint32_t)i;
    *(uint32_t *)(textures[i] + 0x1c) = 7;
    *(uint16_t *)(resources[i] + 0x12) = (uint16_t)(i + 1);
    *(void **)(resources[i] + 0x28) = views[i];
    *(void **)(views[i] + 8) = resources[i];
    if (i < IMAGES)
      *(void **)(views[i] + 0x18) = images[i];
    else if (i >= SAVED)
      *(void **)(views[i] + 0x18) = images[IMAGES + i - SAVED];
  }
}
/* the frame's data as it is when the upscaler is called; w x h in, out_w x out_h out */
static void gta6_frame(uint32_t w, uint32_t h, uint32_t out_w, uint32_t out_h, float jx, float jy) {
  uint8_t *u = program + GTA6_UPSCALER;
  uint32_t sizes[4] = {w, h, out_w, out_h};
  make_images(w, h, out_w, out_h);
  memset(inputs, 0, sizeof inputs);
  *(void **)inputs = textures[1];
  *(void **)(inputs + 8) = textures[3]; /* depth */
  *(void **)(inputs + 0x28) = textures[2];
  *(float *)(inputs + 0x40) = .1f;
  *(float *)(inputs + 0x44) = 5000;
  *(float *)(inputs + 0x48) = .7f;
  layer_frame(w, h, out_w, out_h);
  memcpy(u + 0x44, sizes, 16);
  *(uint32_t *)(program + GTA6_FRAME_INDEX + 0x58) = 0;
  *(uint32_t *)(program + GTA6_FRAME_INDEX + 0x5c) = 1;
  *(float *)(u + 0x190) = jx, *(float *)(u + 0x194) = jy;
  *(float *)(u + 0xc) = 2 * jx, *(float *)(u + 0x10) = -2 * jy;
  for (uint32_t i = 0; i < CTX_SIZE; i += 4)
    *(uint32_t *)(ctx + i) = i * 2654435761u;
  memset(ctx + 0x12610, 0, 0x40);
  *(uint32_t **)(ctx + 0x12610 + 0x10) = commands;
  *(uint32_t **)(ctx + 0x12610 + 0x18) = commands + WORDS;
  *(void **)(ctx + 0x12610 + 0x20) = on_grow;
  *(void **)(ctx + 0x12610 + 0x28) = ctx;
  *(uint32_t *)(ctx + 0x1e690) = 0;
}
