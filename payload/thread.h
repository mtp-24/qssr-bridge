/* Threads of our own inside the running game, without ever attaching to it: no stop, no signal, no
 * borrowed thread. (Attaching broke file streaming in FF7 Rebirth.)
 *
 * A few bytes go into the unused end of the program's writable part. The controller import points
 * there until its next call, which starts one thread and goes on to the real function. That thread
 * makes the calls asked for in a mailbox. The idea is nexHEN's and NineS's (GPL-3.0); this code is
 * our own. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "memory.h"

enum {
  QB_SPARE_LEN = 0x200,
  /* inside it */
  SPARE_FIRST = 0xc0, /* the first thread's mailbox */
  /* A path and an answer, for the second thread's calls. It lies over the part of the first mailbox
   * that only that thread uses, which has ended by then. */
  SPARE_DATA = 0x100,
  SPARE_PATH_LEN = 0x40,
  SPARE_SECOND = 0x150, /* the second thread's mailbox */
};

typedef struct {
  uint64_t create, detach, usleep, attr_init, attr_stack, attr_end;
} thread_functions;

typedef void (*wait_fn)(int ms);

/* what went wrong; THREAD_STUCK and THREAD_NOT_BACK are dangerous. After THREAD_FAILED a thread of
 * ours may be in the game. */
typedef enum {
  THREAD_OK,
  THREAD_FAILED,
  THREAD_NOT_STARTED, /* only from thread_first: no thread was made, and the import is back */
  THREAD_STUCK,       /* a call did not come back */
  THREAD_NOT_BACK,    /* the controller import could not be put back */
} thread_result;

int spare_is_free(const qb_memory *m, uint64_t spare);
/* `slot` must hold `original`, and does so again afterwards. *why: for the log. */
thread_result thread_first(const qb_memory *m, wait_fn wait, uint64_t spare, uint64_t slot,
                           uint64_t original, const thread_functions *f, int seconds,
                           const char **why);
/* from the first one, with a stack of this size */
thread_result thread_second(const qb_memory *m, wait_fn wait, uint64_t spare,
                            const thread_functions *f, uint64_t stack, const char **why);
/* `box`: spare + SPARE_FIRST or spare + SPARE_SECOND */
thread_result thread_call(const qb_memory *m, wait_fn wait, uint64_t box, uint64_t fn,
                          const uint64_t args[6], int ms, uint64_t *answer);
int thread_end(const qb_memory *m, wait_fn wait, uint64_t box);
uint64_t thread_stack(const qb_memory *m, uint64_t box); /* where its stack is; 0: can't be read */
