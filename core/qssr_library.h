/* Facts about the one QSSR library build we know: libScePsmlMfsr2b.prx, SDK 13.00. Offsets are
 * from the start of the loaded library unless a name says "file".
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

/* the user's decrypted file */
#define QSSR_FILE_SIZE 969078
#define QSSR_FILE_SHA256                                                                           \
  {0x75, 0x7a, 0xe2, 0x04, 0x6f, 0xde, 0x31, 0x04, 0x54, 0x82, 0x89, 0xa7, 0x90, 0x8e, 0xc3, 0xb9, \
   0x4a, 0x20, 0xee, 0xcf, 0xf1, 0x2a, 0x20, 0xfe, 0x2e, 0xa0, 0x16, 0xba, 0xe8, 0x4b, 0xe7, 0x5b}

/* The two words that say which SDK the library was made with. A game refuses a library marked newer
 * than itself (0x80020063), so our copy gets the game's own two words. */
#define QSSR_SDK_FILE_OFF 0xba9f8
#define QSSR_SDK_WORD0    0x13590001u
#define QSSR_SDK_WORD1    0x13000062u

/* unused space at the ends of its code and its constants: our agent goes there */
#define QSSR_TEXT_ROOM       0x2d400u
#define QSSR_TEXT_ROOM_END   0x30000u
#define QSSR_RODATA_ROOM     0xb1c00u
#define QSSR_RODATA_ROOM_END 0xb4000u

/* unused, zero, writable from outside: the address of our state goes into the slot */
#define QSSR_STATE_SLOT 0xb7f00u
#define QSSR_STATE      0xe3000u
#define QSSR_STATE_ROOM 0x1000u
#define QSSR_END        0xe25f0u /* the last byte the library itself uses */

/* functions */
#define QSSR_INIT           0xd0u
#define QSSR_CONTEXT_NEED   0x150u
#define QSSR_CONTEXT_CREATE 0x3b0u
#define QSSR_DISPATCH       0x5a0u

/* its own data, read to see whether init went well */
#define QSSR_INIT_STATE     0xe2514u /* 0 fresh, 2 ready */
#define QSSR_READY_FLAG     0xe2418u
#define QSSR_TABLE          0xdc2c8u
#define QSSR_TABLE_LEN      0x330u
#define QSSR_TABLE_FNV      0x0755ef9du
#define QSSR_PROGRAMS_FIRST 0xb81c0u /* GPU programs */
#define QSSR_PROGRAMS_LAST  0xd8700u

#define QSSR_FRAME_WORDS 0x3000u /* command words: it always reserves and fills this much */
