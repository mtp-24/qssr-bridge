/* Pragmata, PPSA02530, 01.200.000: every address of this version. All are offsets from where the
 * program is loaded. Found by reading the program; run on a console in December 2026.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#define PG_VERSION "01.200.000"
#define PG_IMPORTS 786
/* after the last used byte of the writable part; page ends 0xcb10000 */
#define PG_SPARE 0xcb0f390u

/* The start-up of PSSR 1: its argument is the graphics device. It does not ask "is this a Pro?". */
#define PG_START       0x8b779d0u
#define PG_ASKS_MODULE 0x8b77a00u /* where "load the PSSR library" returns to */

/* The graphics device: *(*(*PG_RENDERER + 0x20) + 8), and in it: */
#define PG_RENDERER        0xc88b4b8u
#define PG_RENDERER_DEVICE 0x20u
#define PG_DEVICE_OUTPUT   0x8u   /* two whole numbers: what PSSR would make, unless */
#define PG_DEVICE_IS_4K    0x10u  /* this byte is 1 */
#define PG_DEVICE_HAS_PSSR 0x845u /* byte: the start-up worked */
#define PG_DEVICE_CONTEXT  0x868u

/* The engine's upscalers. *(*PG_UPSCALING + 8) is what is asked for, and leads to what is used:
 * the engine keeps one upscaler at a time, and changes it before a picture. */
#define PG_UPSCALING  0xc88ecd8u
#define PG_ASKED_KIND 0x8u /* which upscaler */
#define PG_ASKED_ON   0xcu /* byte */
#define PG_USED_KIND  0x0u
#define PG_USED_SCALE                                                                              \
  0x10u /* the number of its quality; a change of upscaler makes it 0 (0x1e78710) */
#define PG_USED_MAY    0x28u /* bytes, one for each upscaler: it may be used. Set at the start */
#define PG_USED_OBJECT 0x38u /* the upscaler itself */
#define PG_USED_CHANGE 0x50u /* 0, or how far a change is */
/* Each upscaler takes that number over before a picture; at 0 it draws all of 3840x2160. The place
 * in its table of functions, and the function: */
#define PG_PSSR_TAKES_AT 0xa1c3788u
#define PG_PSSR_TAKES    0x8bde690u
#define PG_FSR1_TAKES_AT 0xa1c2818u
#define PG_FSR1_TAKES    0x8bc7720u
#define PG_KIND_FSR1     3
#define PG_KIND_PSSR     10
/* PSSR's qualities: 1 to 6 draw at .8333, .6667, .6, .5, .4 and .3333 of the picture (0xa156a48) */

/* The game's own code that asks: *(*PG_GRAPHICS + 0xb8) */
#define PG_GRAPHICS    0xc88c678u
#define PG_ASKER       0xb8u
#define PG_ASKER_WANTS 0x48u /* the upscaler of the game's option */
#define PG_ASKER_STEP  0x50u /* 0: nothing to do, 1: ask, 2: wait for it, then set its quality */
#define PG_ASKER_RESTS 3u    /* ours: at any other number it does nothing */

/* The game takes all free memory for its graphics. Here it has just read how much there is, and
 * hands that on: eighteen bytes. Ours take away PG_LESS times 16 MB on the way. */
#define PG_LESS      4
#define PG_BUDGET_AT 0xe57749u
#define PG_BUDGET_STOCK                                                                            \
  {0x48, 0x8b, 0x45, 0x88, 0x48, 0x8b, 0x3d, 0xe4, 0xa6,                                           \
   0xc6, 0x0b, 0x48, 0x8d, 0x75, 0x90, 0x48, 0x89, 0x06}
#define PG_BUDGET_OURS                                                                             \
  {0x66, 0x83, 0x6d, 0x8b, PG_LESS, 0x48, 0x8b, 0x3d, 0xe3,                                        \
   0xa6, 0xc6, 0x0b, 0x48, 0x8d,    0x75, 0x88, 0x66, 0x90}
#define PG_POOL        0xcaa1e08u /* where that memory is; 0 before */
#define PG_SHARED_POOL 0xc97ccc8u /* byte: 1 = the engine shares one pool, and PG_POOL stays 0 */

/* import slots */
#define PG_SLOT_LOAD_MODULE 0xa56ce88u
#define PG_SLOT_IS_PRO      0xa56d300u
#define PG_SLOT_PAD_READ    0xa56d950u
#define PG_SLOT_PSSR        0xa56e488u /* nine in a row, the "1100" kind */

/* the code the above was read from */
#define PG_CHECKS                                                                                  \
  {PG_START, {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56}},                                    \
      {PG_ASKS_MODULE - 5, {0xe8, 0xc0, 0x9d, 0x44, 0x00, 0x85, 0xc0, 0x78}},                      \
      {0x1c909f0, {0x48, 0x8b, 0x47, 0x08, 0x8a, 0x80, 0x45, 0x08}}, /* PG_DEVICE_HAS_PSSR */      \
      {0x21b17c, {0x8a, 0x4a, 0x0c, 0x8b, 0x52, 0x08, 0x89, 0xd6}},  /* what is asked for */       \
      {0x21b184, {0x80, 0x7c, 0x33, 0x28, 0x00, 0x0f, 0x45, 0xc2}},  /* PG_USED_MAY */             \
      {0x179f220, {0x48, 0x8b, 0x47, 0x08, 0x89, 0x70, 0x10, 0xc3}}, /* PG_USED_SCALE */           \
      {0x70a739b, {0x8b, 0x46, 0x50, 0x83, 0xf8, 0x02, 0x0f, 0x84}}, /* PG_ASKER_STEP */           \
      {0x71fbdd, {0x49, 0x8b, 0xb6, 0xb8, 0x00, 0x00, 0x00, 0x48}},  /* PG_ASKER */                \
      {0x71fa63, {0x48, 0x8b, 0x35, 0x0e, 0xcc, 0x16, 0x0c, 0x48}},  /* PG_GRAPHICS */             \
      {0x21b197, {0x44, 0x8b, 0x7b, 0x50, 0x45, 0x85, 0xff, 0x75}},  /* PG_USED_CHANGE */          \
      {0x21b1b1, {0x48, 0x8b, 0x7b, 0x38, 0x48, 0x85, 0xff, 0x0f}},  /* PG_USED_OBJECT */          \
      {0x1e78716, {0x48, 0xb8, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00}}, /* the number becomes 0 */    \
      {0x8bde6e0, {0x89, 0x83, 0x84, 0x00, 0x00, 0x00, 0xeb, 0x0a}}, /* PSSR takes it over */      \
      {0x8bc7763, {0x8b, 0x48, 0x10, 0xeb, 0xe8, 0x48, 0x8b, 0x05}}, /* and FSR 1 */               \
      {0x8b7b35a, {0x49, 0x8b, 0xbe, 0x68, 0x08, 0x00, 0x00, 0x48}}, /* PG_DEVICE_CONTEXT */       \
      {0xe5724b, {0x48, 0x8b, 0x05, 0xb6, 0xab, 0xc4, 0x0b, 0x48}},  /* PG_POOL */
