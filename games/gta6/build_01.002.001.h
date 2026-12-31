/* GTA 6, PPSA38500, 01.002.001: every address of this version. All are offsets from where the
 * program
 * is loaded. Found by reading the program; checked on a console on 2026-12-30 unless noted.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#define GTA6_VERSION "01.002.001"
#define GTA6_IMPORTS 730
/* after the last used byte of the writable part; page ends 0xe7c8000 */
#define GTA6_SPARE 0xe7c5700u

#define GTA6_SLOT_PAD_READ 0xa3ea780u /* import slot */

/* the base console's upscaler: its object, its table, and what the table holds */
#define GTA6_UPSCALER            0xb3d2db0u
#define GTA6_UPSCALER_IN_USE     0xb3d2138u /* pointer to the one in use */
#define GTA6_UPSCALER_VT         0xa34c4e0u
#define GTA6_UPSCALER_VT_EXECUTE (GTA6_UPSCALER_VT + 0x68u)
#define GTA6_UPSCALER_VT_LAST    (GTA6_UPSCALER_VT + 0x30u)
#define GTA6_UPSCALER_VT_AGAIN   (GTA6_UPSCALER_VT + 0x80u)
#define GTA6_EXECUTE             0x62eae60u
#define GTA6_LAST                0x62ea560u /* "last frame's picture" */
#define GTA6_AGAIN               0x62ed320u /* "the same picture again": puts back a kept copy */
#define GTA6_FRAME_INDEX         0xe6b6f90u /* which of two frames' values: +0x58 or +0x5c */

/* what the game's own Pro path calls around its upscaler */
#define GTA6_TRANSITION 0x23f890u  /* (context, is it written?, resource, range, state) */
#define GTA6_SORT       0x250b00u  /* (first, end, count) */
#define GTA6_BARRIERS   0x227e0u   /* (command buffer, entries, count) */
#define GTA6_COPY       0x26a900u  /* (context, to, from): a whole image */
#define GTA6_TRACKED    0xe7bbc50u /* how many resources have a tracked state */

/* the size the game draws at and the one its upscaler makes: two numbers each */
#define GTA6_DRAWN_SIZE  0xd6fabb0u
#define GTA6_OUTPUT_SIZE 0xd6ff360u

/* The one pointer to the function below: nothing calls it directly. */
#define GTA6_UPSCALER_VT_SCALES 0xa34c530u
/* The upscaler's "set the scales" only stores one number twice: drawn and finished picture, both
 * 2/3 of 4K. These are its bytes, and what takes their place: 1/2 and 1. It has the same length. */
#define GTA6_SCALES_AT 0x62eadc0u
#define GTA6_SCALES_STOCK                                                                          \
  {0xc4, 0xe2, 0x79, 0x18, 0x05, 0x23, 0x0c, 0x99, 0x03,                                           \
   0xc5, 0xf8, 0x13, 0x87, 0x90, 0x00, 0x00, 0x00, 0xc3}
/* mov rax, 0x3f8000003f000000; mov [rdi + 0x90], rax; ret */
#define GTA6_SCALES_OURS                                                                           \
  {0x48, 0xb8, 0x00, 0x00, 0x00, 0x3f, 0x00, 0x00, 0x80,                                           \
   0x3f, 0x48, 0x89, 0x87, 0x90, 0x00, 0x00, 0x00, 0xc3}
#define GTA6_SCALES 0xb3d2e40u /* where it stores them, in the upscaler's object */

/* The extra layer: the game's "TAA2" step. Read in the program; runs on a console. */
#define GTA6_LAYER           0xb3d3128u /* its sizes, slots and images; see layer.h */
#define GTA6_LAYER_NUMBERS   0xb3d2cd0u /* the numbers the Pro gives it, at start */
#define GTA6_EMPTY_IMAGE     0xe769ef0u /* in place of the kept layer when starting afresh */
#define GTA6_LAYER_BIND      0x62c5200u /* (inputs) */
#define GTA6_LAYER_BIND_KEEP 0x62c5990u /* (inputs) */
#define GTA6_LAYER_STEP      0x62bb350u /* (step, width, height) */
#define GTA6_GIVE_NUMBERS    0x90520u   /* (context, slot, numbers, size): where they went */
#define GTA6_NOTE_NUMBERS    0x9308d0u  /* (context, slot / 4, that) */
#define GTA6_NOTE_READ       0x92e0d0u  /* (context, slot / 4, 0) */
#define GTA6_SET_TARGETS     0x11ebd40u /* (context, count, textures, also the view's size) */
#define GTA6_SET_DEPTH       0x11eb9d0u /* (context, texture or 0, also the view's size, 0) */
#define GTA6_SET_TECHNIQUE   0x11de090u /* (shader, context, technique, pass) */
#define GTA6_DRAW            0x6e830u   /* (context, points, 0) */
#define GTA6_PLAIN_RASTER    0xe7691c2u /* three of the game's ordinary drawing states */
#define GTA6_PLAIN_BLEND     0xe7693f0u
#define GTA6_PLAIN_DEPTH     0xe6b6664u

#define GTA6_HAZE 0xbf0dc80u /* the heat haze's second image */

#define GTA6_RESETTING 0xe3bdd40u /* two bytes: images are, or are about to be, made again */
#define GTA6_READY     0xe38418cu /* 1 when the graphics are up */

/* The game makes one pool for its graphics at its start, 6236 MB, and leaves about 1 MB free.
 * Its size is a constant in ten places of the code: nine compare with it, the last one makes the
 * pool. The list is from ps5-mvfg (GPL-3.0). */
#define GTA6_POOL 0xe546058u /* the pool, 0 until it is made */
#define GTA6_POOL_SIZE_AT                                                                          \
  {0xc7a3e1,  0xc7a627,  0x148f3b7, 0x64a230e, 0x67a2cf2,                                          \
   0x8480de4, 0x84811d7, 0x8b032ec, 0x8b03968, 0x85443a4}
