/* Facts about the QSSR library, libScePsmlMfsr2b.prx, of the SDKs 12.00 and 13.00. Offsets are
 * from the start of the loaded library unless a name says "file".
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

/* The builds we know. Everything outside this table is the same in both: the parts, where they lie,
 * the functions and the data. */
enum { QSSR_BUILDS = 2 };
#define QSSR_BUILD_TABLE                                                                           \
  {                                                                                                \
      {"13.00", 0x2d3ae, 0x2c5d0, 0x2c5f0, 0x2c500, {0xc6, 0x9e, 0x9e, 0x3d, 0x44, 0xe6, 0x2f,     \
                                                     0x68, 0x18, 0xae, 0x31, 0xfc, 0xd1, 0xf8,     \
                                                     0xb3, 0xd5, 0x90, 0x89, 0x02, 0xac, 0xf7,     \
                                                     0x87, 0x66, 0xaa, 0x26, 0xfd, 0x7d, 0xd7,     \
                                                     0xf9, 0x39, 0x7b, 0x8e}},                     \
      {"12.00", 0x2ca5e, 0x2bc80, 0x2bca0, 0x2bbb0, {0x3d, 0xfb, 0xbb, 0x0a, 0x2d, 0x9a, 0x41,     \
                                                     0x0a, 0x11, 0xad, 0x03, 0x46, 0xa2, 0xe0,     \
                                                     0xef, 0x30, 0x73, 0xc9, 0x59, 0x6f, 0xf9,     \
                                                     0x6d, 0x2c, 0x4f, 0xd7, 0xe3, 0x43, 0x55,     \
                                                     0x8b, 0x72, 0xf3, 0xb1}},                     \
  }
typedef struct {
  const char *sdk;
  uint32_t code_end;
  /* its jumps to three system functions: "jmp [slot]", 6 bytes */
  uint32_t jump_most, jump_find, jump_is_pro;
  uint8_t loaded_sha256[32]; /* see library_build.c, is_build() */
} qssr_build;
/* the places those jumps read */
#define QSSR_SLOT_MOST   0xb6310u
#define QSSR_SLOT_FIND   0xb6320u
#define QSSR_SLOT_IS_PRO 0xb62a8u

#define QSSR_FILE_LEAST 0xec850u /* a shorter file lacks something */
#define QSSR_FILE_MOST  0xf0000u

/* The two words that say which SDK the library was made with. A game refuses a library marked newer
 * than itself (0x80020063), so our copy gets the game's own two words. */
#define QSSR_SDK_FILE_OFF 0xba9f8

/* unused space right behind its code: stand-ins for functions an old firmware lacks */
#define QSSR_STAND_INS     0x2d3b0u
#define QSSR_STAND_INS_END 0x2d400u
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
