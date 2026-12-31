/* The run marker: a file that is there while a game is changed. Found at a start, it says that the
 * last run did not end cleanly.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

typedef enum {
  MARKER_NONE,
  MARKER_THIS_BOOT, /* a run went wrong since the console started */
  MARKER_OLD,       /* one before that did: clear it once that is noted */
} marker_kind;

/* Where the kernel is: random at each start of the console, kept through rest mode. Set it first.
 */
extern uint64_t marker_boot;
extern char marker_game[64]; /* the game of the marker that was found */

marker_kind marker_look(void);
int marker_set(const char *game); /* 0 = done */
void marker_clear(void);

/* for the tests */
marker_kind marker_judge(const char *text, uint64_t boot);
