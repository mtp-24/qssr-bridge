/* Silent Hill 2, PPSA08709, 01.006.000: every address of this version. All are offsets from where
 * the program is loaded. Found by reading the program of a backport; the original is expected to
 * have the same, and nothing is changed if it doesn't. Runs on a console.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#define SH2_VERSION "01.006"
#define SH2_IMPORTS 1771
/* of the controller; seen on the console */
#define SH2_READS_PER_PICTURE 4
#define SH2_READS_PER_SECOND  120 /* at 30 pictures a second; 240 at 60 */
/* after the last used byte of the writable part; page ends 0x841c000 */
#define SH2_SPARE 0x841bd50u

/* The PSSR plug-in's start-up, and where its two questions to the system return to */
#define SH2_START       0x160c460u
#define SH2_ASKS_PRO    0x160c499u
#define SH2_ASKS_MODULE 0x160c582u
/* pointers it fills: PSSR itself, the upscaler, and what offers it to the engine's pictures */
#define SH2_PSSR        0x815c5e8u
#define SH2_PSSR_VT     0x7429830u
#define SH2_UPSCALER    0x815c5e0u
#define SH2_UPSCALER_VT 0x74298c0u
#define SH2_EXTENSION   0x815c5f0u
#define SH2_ENGINE      0x83ea0b8u /* the engine object, 0 until it is made */
#define SH2_ENGINE_LIST 0xd70u /* in it: the list the start-up adds SH2_EXTENSION to */

/* The engine's settings ("console variables"): their manager and its table */
#define SH2_SETTINGS      0x81ec1f8u
#define SH2_SETTINGS_VT   0x778fd60u
#define SH2_SETTINGS_FIND 0xb8u /* (manager, name, 1): one setting */
/* in a setting's own table */
#define SH2_SETTING_SET   0x88u /* (setting, text, priority) */
#define SH2_SETTING_INT   0x98u
#define SH2_SETTING_FLOAT 0xa0u
#define SH2_SETTING_FLAGS 0x18u       /* in the setting: the top byte is who set it last */
#define SH2_PRIORITY      0x09000000u /* the highest the plug-in itself uses */

#define SH2_THREAD_TAG 0x360u /* see pssr1_facts.thread_tag */

/* import slots */
#define SH2_SLOT_LOAD_MODULE 0x7f4d160u
#define SH2_SLOT_IS_PRO      0x7f4ce08u /* the backport's leads to a "return 0" in the program */
#define SH2_SLOT_PAD_READ    0x7f4fb78u
#define SH2_SLOT_PSSR        0x7f50250u /* nine in a row */
#define SH2_PSSR_KIND        900 /* which of Sony's entry points they are */
