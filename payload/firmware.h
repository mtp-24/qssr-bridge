/* May QSSR run on this firmware? On one where it was seen to work: yes. On any other the first PS5
 * game that is opened is only looked at, by reading. If all is there, QSSR may run from the next
 * start of a game on. In each game it is looked up once more what that one has loaded: a backport
 * may bring what an old firmware lacks. The answer is kept in firmware.txt. If the console stops,
 * or a run ends badly, on such a firmware, QSSR stays off until the player asks for another try.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

typedef enum {
  FIRMWARE_KNOWN,   /* it works there */
  FIRMWARE_PASSED,  /* all that is needed is there */
  FIRMWARE_NEW,     /* not looked at yet */
  FIRMWARE_FAILED,  /* something is missing or different */
  FIRMWARE_STOPPED, /* the last try there went wrong */
} firmware_state;

typedef struct {
  firmware_state state;
  char version[8];   /* "14.42" */
  char result[128];  /* of the last look, or "" */
  char report[5000]; /* lines, for whoever adds this firmware */
} firmware_facts;

/* version: as the kernel gives it. went_wrong: the game in which the run before this start of the
 * console did, 0 = it did not. Returns 0 = noted, so that it may be forgotten elsewhere. */
int firmware_start(uint32_t version, const char *went_wrong);
const firmware_facts *firmware_look(void);
int firmware_allows(void);
/* Has the game that runs all that QSSR needs? On every firmware. 0 = yes, else why not.
 * *stand_ins: QB_STAND_IN_... for functions the console lacks and we have. *is_certain: it lacks
 * something; otherwise it was closed or could not be read. */
const char *firmware_suits_game(unsigned *stand_ins, int *is_certain);
void firmware_wait(void); /* looks at games until QSSR may run; answers the page meanwhile */
/* 1 = QSSR runs on a firmware nobody told us of: ask the player how. Only once, also after a
 * restart, until the player wishes for another look. */
int firmware_asks(void);
void firmware_again(void); /* the player's wish: look once more */
