/* Loads the console's libraries into a Mac process (x86-64, under Rosetta) and gives them just
 * enough system functions to run without a GPU. Addresses are the same in every run.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

typedef struct {
  uint8_t *qssr, *agc;
  uint64_t agc_init; /* its sceAgcInit */
  uint64_t agc_size;
  uint64_t direct_memory;
  uint8_t *context_memory; /* where QSSR's memory was mapped, after its context was made */
  uint64_t context_size;
} console;

typedef struct {
  const uint8_t *text, *rodata;
  uint32_t text_len, rodata_len;
} agent_code;

/* A game's own libSceAgc instead of the one in the folder; a signed file is fine. 0 = no */
extern const char *console_other_agc;

/* folder: holds libScePsmlMfsr2b.prx, libSceAgc.sprx, libSceAgcDriver.sprx, libSceLibcInternal.sprx
 * (decrypted, 14.42). agent: 0 = the library as it is. The game's own sceAgcInit has run. */
void console_open(console *c, const char *folder, const agent_code *agent);
void console_open_file(console *c, const char *folder, const char *qssr_file);

/* From the environment: QSSR_FILE: another file with QSSR's library; LACKS: the functions this
 * console lacks (QB_STAND_IN_...), a call of one is a failure; STAND_INS: those ours are put in
 * for. */

/* the system functions an agent's state needs */
int console_allocate(uint64_t, uint64_t, uint64_t, uint64_t, int, uint64_t *);
int console_query(const void *, uint64_t *, uint64_t *, uint32_t *);
int console_available(uint64_t, uint64_t, uint64_t, uint64_t *, uint64_t *);
extern uint64_t console_free_memory;
extern int console_submits;       /* things sent to the GPU: must stay 0 */
extern int console_missing_calls; /* calls to functions this loader does not have */

/* a GPU image descriptor: 2D, linear */
void console_image(uint32_t d[8], uint64_t at, uint32_t w, uint32_t h, uint32_t format);
