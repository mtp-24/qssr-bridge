/* One game, from waiting for it to its end. The release then starts again with the next one, so
 * nothing here may remember anything of the game before.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

/* How far a run goes; for first tests on a console, one step more each time (make STAGE=n):
 *   0  only what a game needs at its start (`early`)
 *   1  threads of ours, nothing else
 *   2  load the library; games whose agent sets itself up are connected too, but only pass things
 * on 3  QSSR gets its memory and context 4  everything; off until the button is pressed 5
 * everything; on by itself (the release) */
extern int session_stage;

_Noreturn void session_run(void);

/* leaves the process; the tests have their own */
_Noreturn void session_leave(int code);
