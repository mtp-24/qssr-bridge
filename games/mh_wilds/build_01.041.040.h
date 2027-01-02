/* Monster Hunter Wilds, PPSA07862, 01.041.040: every address of this version. All are offsets
 * from where the program is loaded. Verified on a base PS5 (FW 13.60).
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#define MHW_VERSION "01.041.040"
#define MHW_IMPORTS 853
/* after the last used byte of the writable part (0x18fcdcd9); page ends 0x18fd0000 */
#define MHW_SPARE 0x18fcdce0u

/* The start-up of PSSR 1: its argument is the graphics device. It does not ask "is this a Pro?". */
#define MHW_START       0xfbeb850u
#define MHW_ASKS_MODULE 0xfbeb880u /* where "load the PSSR library (0x137)" returns to */

/* The graphics device: *(*(*MHW_RENDERER + 0x20) + 8), and in it: */
#define MHW_RENDERER        0x18cc4290u
#define MHW_RENDERER_DEVICE 0x20u
#define MHW_DEVICE_OUT_W    0x5c4u /* float: 3840.0f (0x45700000) when VideoOut is 4K */
#define MHW_DEVICE_OUT_H    0x5c8u /* float: 2160.0f (0x45070000) when VideoOut is 4K */
#define MHW_DEVICE_HAS_PSSR 0xac5u /* byte: the start-up worked */
#define MHW_DEVICE_CONTEXT  0xae8u

/* The engine's upscalers. *(*MHW_UPSCALING + 8) is what is asked for, and leads to what is used:
 * the engine keeps one upscaler at a time, and changes it before a picture. */
#define MHW_UPSCALING     0x18d0d3d0u
#define MHW_ASKED_KIND    0x8u  /* which upscaler */
#define MHW_ASKED_ON      0xcu  /* byte */
#define MHW_USED_KIND     0x0u
#define MHW_USED_OVERRIDE 0x9u  /* byte: when non-zero, 0xfda6890 ignores asked->kind */
#define MHW_USED_SCALE    0x10u /* quality index; switching upscalers zeros it (0xfda7170) */
#define MHW_USED_MAY      0x28u /* bytes, one for each upscaler: it may be used */
#define MHW_USED_OBJECT   0x38u /* the upscaler itself */
#define MHW_USED_CHANGE   0x50u /* 0, or how far a change is */

/* Each upscaler takes the quality index over before a picture; at 0 it draws full 3840x2160.
 * Vtable slot (R_X86_64_RELATIVE target) and function: */
#define MHW_PSSR_TAKES_AT 0x1219af68u
#define MHW_PSSR_TAKES    0xfda85f0u
#define MHW_FSR1_TAKES_AT 0x1219a4d8u
#define MHW_FSR1_TAKES    0xfd93530u
#define MHW_FSR2_TAKES_AT 0x1219a618u
#define MHW_FSR2_TAKES    0xfd95f90u
#define MHW_FSR3_TAKES_AT 0x1219a758u
#define MHW_FSR3_TAKES    0xfda0620u

#define MHW_KIND_FSR1 3u
#define MHW_KIND_FSR2 4u
#define MHW_KIND_FSR3 5u
#define MHW_KIND_PSSR 10u
/* PSSR qualities (0x1212d4d0): 1..6 = .8333, .6667, .6, .5, .4, .3333.
 * FSR 1 qualities (0x1212d488): 1..5 = .7692, .6667, .5882, .5, .3333. */

#define MHW_POOL        0x18f61318u /* allocated direct memory base; 0 before */
#define MHW_SHARED_POOL 0x18e364a8u /* byte: 1 = shared pool path (12,186 MB on base PS5) */

/* Shared-pool direct memory budget at 0x97e361 (9 bytes): `sub rax, rbx; and rax, ~0x3fffff`
 * -> `sub rax, rbx; sub rax, 0x5000000` (leaves 80 MB free; 12186 - 80 MB stays 2 MB aligned). */
#define MHW_SHARED_BUDGET_AT  0x97e361u
#define MHW_SHARED_BUDGET_VAL 0x18e36498u
#define MHW_SHARED_BUDGET_STOCK                                                                    \
  {0x48, 0x29, 0xd8, 0x48, 0x25, 0x00, 0x00, 0xc0, 0xff}
#define MHW_SHARED_BUDGET_OURS                                                                     \
  {0x48, 0x29, 0xd8, 0x48, 0x2d, 0x00, 0x00, 0x00, 0x05}

/* import slots */
#define MHW_SLOT_LOAD_MODULE 0x12a46fb0u
#define MHW_SLOT_IS_PRO      0x12a47490u
#define MHW_SLOT_PAD_READ    0x12a47b38u
#define MHW_SLOT_PSSR        0x12a48828u /* nine in a row, the "900" kind */

/* the code the above was read from */
#define MHW_CHECKS                                                                                 \
  {MHW_START, {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56}},                                   \
      {MHW_ASKS_MODULE - 5, {0xe8, 0x50, 0xb4, 0x64, 0x00, 0x85, 0xc0, 0x78}},                     \
      {0xfbe8440, {0x48, 0x8b, 0x47, 0x08, 0x8a, 0x80, 0xc5, 0x0a}}, /* MHW_DEVICE_HAS_PSSR */     \
      {0xfbfcbe7, {0x49, 0x8b, 0xbe, 0xe8, 0x0a, 0x00, 0x00, 0x48}}, /* MHW_DEVICE_CONTEXT */      \
      {0xfda691b, {0x40, 0x8a, 0x7b, 0x08, 0x80, 0x7c, 0x33, 0x28}}, /* MHW_USED_MAY */            \
      {0xfda6c20, {0x48, 0x8b, 0x47, 0x08, 0x89, 0x70, 0x10, 0xc3}}, /* MHW_USED_SCALE */          \
      {0xfda694b, {0x44, 0x8b, 0x7b, 0x50, 0x45, 0x85, 0xff, 0x75}}, /* MHW_USED_CHANGE */         \
      {0xfda6c44, {0x48, 0x8b, 0x78, 0x38, 0x48, 0x85, 0xff, 0x74}}, /* MHW_USED_OBJECT */         \
      {0xfda7176, {0x48, 0xb8, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00}}, /* switch zeros scale */      \
      {0xfda8640, {0x89, 0x83, 0x84, 0x00, 0x00, 0x00, 0xeb, 0x0a}}, /* PSSR takes quality */      \
      {0xfd93587, {0x89, 0x43, 0x0c, 0xeb, 0x2a, 0x48, 0x8b, 0x05}}, /* FSR 1 takes quality */     \
      {0xfda0652, {0x89, 0x43, 0x2c, 0xc6, 0x43, 0x30, 0x01, 0x49}}, /* FSR 3 takes quality */     \
      {0xac3964, {0xc5, 0xfa, 0x11, 0x83, 0xc4, 0x05, 0x00, 0x00}},  /* MHW_DEVICE_OUT_W */        \
      {0xac40aa, {0x4c, 0x8d, 0x0d, 0x67, 0xd2, 0x49, 0x18, 0xb9}},  /* MHW_POOL */                \
      {0xac4085, {0x80, 0x3d, 0x1c, 0x24, 0x37, 0x18, 0x00, 0x74}},  /* MHW_SHARED_POOL */         \
      {0xfd66086, {0x48, 0x8b, 0x05, 0x03, 0xe2, 0xf5, 0x08, 0x48}}, /* MHW_RENDERER */            \
      {0x82365fd, {0x48, 0x8b, 0x05, 0xcc, 0x6d, 0xad, 0x10, 0x48}}, /* MHW_UPSCALING */           \
      {0x8235eb0, {0x80, 0x7e, 0x50, 0x00, 0x74, 0x40, 0xff, 0xc8}}, /* asker dirty flag */
