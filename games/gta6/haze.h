/* The heat haze after the game made its images anew, on the payload's side. Nothing ever writes the
 * haze's second image, an eighth of the picture, so whatever its memory held before bends or greys
 * far things until the next start. ps5-mvfg found this and which image it is (GPL-3.0); the code is
 * our own. The image is filled with zeros once, as it is after a clean start.
 *
 * The game is not paused: right before every write it is checked that the image is still the same
 * one and that no change is under way.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../payload/game.h"
#include "../../payload/log.h"
#include "build_01.002.001.h"
#include <string.h>

enum { HAZE_W = 480, HAZE_H = 272, HAZE_PIECE = 0x1000 };

typedef struct {
  uint64_t object, at, bytes;
  uint32_t d[8]; /* the GPU's descriptor */
} haze_image;

static uint32_t haze_width(const uint32_t *d) {
  return (d[1] >> 30 | (d[2] & 0xfff) << 2) + 1;
}
static uint32_t haze_height(const uint32_t *d) {
  return (d[2] >> 14 & 0x3fff) + 1;
}

/* bytes of a plain 2D image made of 64 KB blocks; 0: anything else */
static uint64_t haze_bytes(const uint32_t *d) {
  uint32_t format = d[1] >> 20 & 0x1ff, tiling = d[3] >> 20 & 31;
  uint32_t w = haze_width(d), h = haze_height(d), shift; /* 1 << shift bytes a pixel */
  if (!format || format > 71)
    return 0;
  shift = format <= 6 ? 0 : format <= 19 ? 1 : format <= 61 ? 2 : 3;
  int in_blocks = (tiling >= 8 && tiling <= 11) || (tiling >= 16 && tiling <= 19) ||
                  (tiling >= 24 && tiling <= 27);
  if (!in_blocks || d[3] >> 28 != 9 || (d[3] >> 12 & 0xff) || w > HAZE_W || h > HAZE_H)
    return 0;
  if (d[7] || d[6] >> 24 || (d[6] >> 21 & 1))
    return 0; /* compressed */
  uint32_t pixels = 16 - shift, block_w = 1u << (pixels + 1) / 2, block_h = 1u << pixels / 2;
  uint64_t across = (w + block_w - 1) / block_w, down = (h + block_h - 1) / block_h;
  return across * down << 16;
}

static int haze_is_address(uint64_t v) {
  return v >= 0x10000 && !(v >> 47);
}

/* 1 = here it is, 0 = not there right now, or being changed */
static int haze_look(const qb_place *p, haze_image *z) {
  static const uint32_t steps[3] = {8, 0x28, 0x18};
  uint8_t resetting[2] = {1, 1};
  memset(z, 0, sizeof *z);
  if (read_surely(p->data, p->base + GTA6_RESETTING, resetting, 2) || resetting[0] ||
      resetting[1] || read_surely(p->data, p->base + GTA6_HAZE, &z->object, 8) ||
      !haze_is_address(z->object))
    return 0;
  uint64_t at = z->object;
  for (int i = 0; i < 3; i++) {
    uint64_t next = 0;
    if (read_surely(p->data, at + steps[i], &next, 8) || !haze_is_address(next))
      return 0;
    at = next;
  }
  if (read_surely(p->data, at, z->d, sizeof z->d) || !z->d[3])
    return 0;
  z->at = ((uint64_t)(z->d[1] & 0xff) << 32 | z->d[0]) << 8;
  z->bytes = haze_bytes(z->d);
  return 1;
}

static int haze_is_same(const qb_place *p, const haze_image *a) {
  haze_image now;
  return haze_look(p, &now) && !memcmp(a, &now, sizeof now);
}

static int haze_is_zero(const uint8_t *b) {
  return !b[0] && !memcmp(b, b + 1, HAZE_PIECE - 1);
}

/* 1 = cleared or clear already, 0 = can't be, -1 = the image changed meanwhile */
static int haze_clear(const qb_place *p, const haze_image *a, uint64_t at, uint32_t *held_data) {
  static const uint8_t zeros[HAZE_PIECE];
  static uint8_t b[HAZE_PIECE];
  /* memory the first way refuses may be open to the other */
  const qb_memory *const ways[2] = {p->data, p->code};
  int counted = 0;
  for (int i = 0; i < 2; i++) {
    if (read_surely(ways[i], at, b, sizeof b))
      continue;
    if (haze_is_zero(b))
      return 1;
    *held_data += !counted;
    counted = 1;
    if (!haze_is_same(p, a))
      return -1;
    if (!write_surely(ways[i], at, zeros, sizeof zeros))
      return 1;
  }
  return 0;
}

/* Called again and again. `made` counts how often the game made its images. */
static void haze_tick(const qb_place *p, uint32_t made, int anew) {
  static uint32_t done, tries;
  static haze_image last;
  haze_image a;
  if (anew || made < done)
    done = 0; /* the game was opened anew */
  if (made == done) {
    tries = 0;
    return;
  }
  if (++tries == 100)
    say("heat haze image: not found or not settled after 100 looks; looking on");
  if (!haze_look(p, &a)) {
    memset(&last, 0, sizeof last);
    return;
  }
  if (memcmp(&a, &last, sizeof a)) {
    last = a;
    return;
  }
  /* the same twice: settled */
  memset(&last, 0, sizeof last);
  if (!a.bytes || !haze_is_address(a.at) || a.at & 0xffff) {
    say("heat haze image: not as expected, left alone: %08x %08x %08x %08x %08x %08x %08x %08x",
        a.d[0], a.d[1], a.d[2], a.d[3], a.d[4], a.d[5], a.d[6], a.d[7]);
    done = made;
    return;
  }
  uint32_t held_data = 0, failed = 0;
  for (uint64_t off = 0; off < a.bytes; off += HAZE_PIECE) {
    int r = haze_clear(p, &a, a.at + off, &held_data);
    if (r < 0)
      return; /* from the start next time */
    failed += !r;
  }
  if (!haze_is_same(p, &a))
    return;
  done = made;
  say("heat haze image: %ux%u, %u of %u pieces held old data, %u could not be read or cleared",
      haze_width(a.d), haze_height(a.d), held_data, (uint32_t)(a.bytes / HAZE_PIECE), failed);
}
