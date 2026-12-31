/* FF7 Rebirth, PPSA08668, 01.080.000: every address of this version. All are offsets from where the
 * program is loaded. Found by reading the program; checked on a console on 2026-12-30.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#define FF7R_VERSION "01.080"
#define FF7R_IMPORTS 1818
/* after the last used byte of the writable part; page ends 0xeb00000 */
#define FF7R_SPARE 0xeaffd50u

/* The upscaler's start-up function, and where its two questions to the system return to */
#define FF7R_START        0x1744b70u
#define FF7R_ASKS_PRO     0x1744baeu
#define FF7R_ASKS_MODULE  0x1744bc0u
#define FF7R_STARTED      0xc805ca0u /* byte: 1 after start-up */
#define FF7R_UPSCALER     0xc805d20u /* the upscaler object, its table, and the pointer to it */
#define FF7R_UPSCALER_VT  0xb97c268u
#define FF7R_UPSCALER_PTR 0xea23fd0u

/* The game's "which upscaler" setting: 0 its own, 2 PSSR. The pointer after the object's leads
 * to two
 * values, the game thread's and the render thread's. */
#define FF7R_METHOD        0xea20a48u
#define FF7R_METHOD_VT     0xbe95710u
#define FF7R_METHOD_SET    0x88u       /* its "set" function in that table */
#define FF7R_METHOD_SET_BY 0x09000000u /* the priority the game's own code uses */

/* The smallest and largest drawing size, in percent of the output's sides, between which the game
 * varies it: each a setting for a decimal number, laid out like the one above. */
#define FF7R_SMALLEST      0xea91d08u /* r.DynamicRes.MinScreenPercentage */
#define FF7R_LARGEST       0xea91d20u /* r.DynamicRes.MaxScreenPercentage */
/* 1 in the menu's Performance mode: the last step gives each 2x2 block of screen pixels one
 * colour, unless "smooth" is chosen. 0 in Graphics mode, and with PSSR on a Pro. Laid out like the
 * first. */
#define FF7R_BLOCKS        0xea1bc00u /* r.DeviceCorrector.Resolution.Segment */
#define FF7R_DECIMAL_VT    0xbe957e0u
#define FF7R_SETTING_FLAGS 0x18u /* in a setting: the top byte is who set it last */

/* import slots */
#define FF7R_SLOT_LOAD_MODULE 0xc774b48u
#define FF7R_SLOT_IS_PRO      0xc777100u
#define FF7R_SLOT_PAD_READ    0xc777708u
#define FF7R_SLOT_PSSR        0xc7780a0u /* thirteen in a row */
