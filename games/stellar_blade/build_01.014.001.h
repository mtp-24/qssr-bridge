/* Stellar Blade, PPSA13195, 01.014.001: every address of this version. All are offsets from where
 * the program is loaded. Found by reading the program; run on a console on 31 December 2026.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#define SB_VERSION "01.014.001"
#define SB_IMPORTS 1817
/* after the last used byte of the writable part; page ends 0x8404000 */
#define SB_SPARE 0x84026d0u

/* The PSSR plug-in's start-up. Its argument is the plug-in object. "Is this a Pro?" was asked when
 * the program started: the answer is a byte, next to "it was asked". */
#define SB_START       0x2ba2340u
#define SB_ASKS_PRO    0x2ba2679u /* where its questions return to; this one is not asked again */
#define SB_ASKS_MODULE 0x2ba2391u
#define SB_IS_PRO      0x81399d8u
#define SB_ASKED_PRO   0x81399e0u
#define SB_STARTED     0x81398a0u /* byte: 1 after start-up */
#define SB_NUMBERS_SET 0x81398d8u /* byte: the plug-in's numbers are in the settings */
#define SB_RUNNING     0x82869a8u /* then leads to the plug-in's second table */

/* How the program itself finds that object: name(out, text, 1), then module(list, name, &result) */
#define SB_NAME         0x37e30u
#define SB_MODULE       0x2c9600u
#define SB_MODULES      0x82295c0u /* the list, and the byte that says it exists */
#define SB_MODULES_MADE 0x8229988u
#define SB_PLUG_IN      0x6fc6d2au /* the text SIE_MFSRUpscaler */
#define SB_PLUG_IN_VT   0x75d78c0u

/* How the program tells its main thread from others */
#define SB_THREAD_ID  0x57e92b0u /* its link to the system's "which thread is this?" */
#define SB_MAIN_KNOWN 0x821f212u
#define SB_MAIN_ID    0x821f214u

/* The menu's graphics mode writes which upscaler it wants, and a countdown. When that is over, the
 * settings are written and it is below 0. Only Balanced (Pro on a Pro) wants one: FSR 2 on a base
 * console, PSSR on a Pro. */
#define SB_COUNTDOWN  0x80e720cu
#define SB_WANTS_FSR2 0x817f160u
#define SB_WANTS_PSSR 0x817f164u

/* Settings: a pointer to the object, then one to its two values, the game thread's and the render
 * thread's. */
#define SB_PSSR          0x81398b0u  /* r.SIE.PSSR.Enable */
#define SB_FSR2          0x81360f0u  /* r.FidelityFX.FSR2.Enabled */
#define SB_FSR2_TEXTURES 0x8136120u  /* its option to change SB_TEXTURES; read at 0x2fa67a */
#define SB_SIZE          0x81ed138u  /* r.ScreenPercentage */
#define SB_SMALLEST      0x83931c8u  /* r.DynamicRes.MinScreenPercentage */
#define SB_LARGEST       0x83931e0u  /* r.DynamicRes.MaxScreenPercentage */
#define SB_TEXTURES      0x832e360u  /* r.ViewTextureMipBias.Offset */
#define SB_UPSAMPLING    0x83b1178u  /* r.TemporalAA.Upsampling */
#define SB_SAMPLES       0x832e290u  /* r.TemporalAASamples */
#define SB_SCALE_SAMPLES 0x832e2a8u  /* r.TemporalAAScaleSamples */
#define SB_INVERT_X      0x832e2c0u  /* r.InvertTemporalJitterX */
#define SB_INVERT_Y      0x832e2d8u  /* r.InvertTemporalJitterY */
#define SB_WHOLE_VT      0x7763d58u  /* the table of a setting for a whole number, */
#define SB_DECIMAL_VT    0x7763e28u  /* and for a decimal one */
#define SB_SETTING_SET   0x88u       /* "set" in both */
#define SB_SETTING_FLAGS 0x18u       /* in a setting: the top byte is who set it last */
#define SB_SETTING_BY    0x09000000u /* as the game's mode sets the two upscalers */

/* import slots */
#define SB_SLOT_LOAD_MODULE 0x7f36ac0u
#define SB_SLOT_IS_PRO      0x7f379b8u
#define SB_SLOT_PAD_READ    0x7f38290u
#define SB_SLOT_PSSR        0x7f38bb8u /* thirteen in a row */

/* What the payload compares before it writes anything: eight bytes of the program at each place
 * whose address we call, answer to, or took a variable's address from. */
#define SB_CHECKS                                                                                  \
  {SB_START, {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56}},                                    \
      {0x2ba236f, {0x0f, 0xb6, 0x05, 0x6a, 0x76, 0x59, 0x05, 0x84}}, /* reads SB_ASKED_PRO */      \
      {0x2ba237e, {0x80, 0x3d, 0x53, 0x76, 0x59, 0x05, 0x00, 0x74}}, /* reads SB_IS_PRO */         \
      {0x2ba238c, {0xe8, 0xaf, 0x9a, 0xc4, 0x02, 0x85, 0xc0, 0x79}}, /* SB_ASKS_MODULE */          \
      {0x2ba2674, {0xe8, 0xb7, 0xb5, 0xc4, 0x02, 0x85, 0xc0, 0x48}}, /* SB_ASKS_PRO */             \
      {0x2ba27ec, {0x3b, 0x05, 0x22, 0xca, 0x67, 0x05, 0x0f, 0x85}}, /* reads SB_MAIN_ID */        \
      {SB_NAME, {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56}},                                 \
      {SB_MODULE, {0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56}},                               \
      {SB_THREAD_ID, {0xff, 0x25, 0x42, 0xc2, 0x74, 0x02, 0x68, 0x11}},                            \
      {0x33e200e, {0x8b, 0x05, 0xf8, 0x51, 0xd0, 0x04, 0x85, 0xc0}}, /* reads SB_COUNTDOWN */      \
      {0x33e205f, {0x8b, 0x15, 0xfb, 0xd0, 0xd9, 0x04, 0x48, 0x8d}}, /* reads SB_WANTS_FSR2 */     \
      {0x33e20d1, {0x8b, 0x15, 0x8d, 0xd0, 0xd9, 0x04, 0x48, 0x8d}}, /* reads SB_WANTS_PSSR */
