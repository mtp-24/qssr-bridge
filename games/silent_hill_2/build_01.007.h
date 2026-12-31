/* Silent Hill 2, PPSA08709, 01.007.000: every address of this version. All are offsets from where
 * the program is loaded. Found by reading the program. Runs on a console.
 * This version has a much newer Unreal Engine than 01.006.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#define SH2_VERSION "01.007"
#define SH2_IMPORTS 1882
/* of the controller; seen on the console */
#define SH2_READS_PER_PICTURE 1
#define SH2_READS_PER_SECOND  60 /* at 60 pictures a second */
/* after the last used byte of the writable part; page ends 0x975c000: exactly what is needed */
#define SH2_SPARE 0x975be00u

/* The PSSR plug-in's start-up, and where its two questions to the system return to */
#define SH2_START       0x5d6d470u
#define SH2_ASKS_PRO    0x5d6d4acu
#define SH2_ASKS_MODULE 0x5d6d5a5u
/* pointers it fills: PSSR itself, the upscaler, and what offers it to the engine's pictures */
#define SH2_PSSR        0x9702708u
#define SH2_PSSR_VT     0x8fef4f0u
#define SH2_UPSCALER    0x9702700u
#define SH2_UPSCALER_VT 0x8fef590u
#define SH2_EXTENSION   0x9702710u
#define SH2_ENGINE      0x967ec18u /* the engine object, 0 until it is made */
#define SH2_ENGINE_LIST 0xfd8u /* in it: the list the start-up adds SH2_EXTENSION to (0x353ae62) */

/* The engine's settings ("console variables"): their manager and its table */
#define SH2_SETTINGS      0x944ea20u
#define SH2_SETTINGS_VT   0x7e3f310u
#define SH2_SETTINGS_FIND 0xc0u /* (manager, name, 1): one setting */
/* in a setting's own table */
#define SH2_SETTING_SET   0xb0u /* (setting, text, priority, tag) */
#define SH2_SETTING_INT   0xc8u
#define SH2_SETTING_FLOAT 0xd0u
#define SH2_SETTING_FLAGS 0x18u       /* in the setting: the top byte is who set it last */
#define SH2_PRIORITY      0x0d000000u /* the highest the plug-in itself uses */

#define SH2_THREAD_TAG 0x10b0u /* see pssr1_facts.thread_tag; set at 0xbae12 */

/* import slots */
#define SH2_SLOT_LOAD_MODULE 0x92576d0u
#define SH2_SLOT_IS_PRO      0x9257860u
#define SH2_SLOT_PAD_READ    0x9257e70u
#define SH2_SLOT_PSSR        0x925afa0u /* nine in a row */
#define SH2_PSSR_KIND        1100 /* which of Sony's entry points they are */
