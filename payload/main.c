/* The start on the console: one copy only, crash handler, firmware, the user's file.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "firmware.h"
#include "log.h"
#include "marker.h"
#include "mount.h"
#include "session.h"
#include "store.h"
#include <errno.h>
#include <fcntl.h>
#include <ps5/kernel.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/file.h>
#include <ucontext.h>
#include <unistd.h>

#ifndef STAGE
#define STAGE QB_STAGE_ALL
#endif

static jmp_buf next_game;

/* The release goes on with the next game. After a bad end it stops: something may be left over. */
_Noreturn void session_leave(int code) {
  if (!code && session_stage == QB_STAGE_ALL)
    longjmp(next_game, 1);
  _exit(code);
}

/* In a crash handler only write() is safe. */
static void put(const char *s) {
  if (write(log_file(), s, strlen(s)) < 0)
    return;
}
static void put_hex(const char *name, uint64_t v) {
  char b[17] = {0};
  for (int i = 0; i < 16; i++)
    b[15 - i] = "0123456789abcdef"[v >> (4 * i) & 15];
  put(name);
  put(b);
}
/* This payload's own faults. The marker stays. */
static void on_fault(int signal, siginfo_t *info, void *context) {
  put("FAULT");
  put_hex(" signal ", (uint64_t)signal);
  put_hex(" address ", (uint64_t)info->si_addr);
  put_hex(" code at ", (uint64_t)((ucontext_t *)context)->uc_mcontext.mc_rip);
  put("\n");
  if (mount_drop() < 0)
    put("a folder is left in the game: close it and restart the console\n");
  fsync(log_file());
  _exit(2);
}

static void catch_faults(void) {
  static const int faults[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP, SIGABRT, SIGSYS};
  static const int ignored[] = {SIGPIPE, SIGTERM, SIGHUP, SIGINT};
  struct sigaction a;
  memset(&a, 0, sizeof a);
  a.sa_sigaction = on_fault;
  a.sa_flags = SA_SIGINFO | (int)SA_RESETHAND;
  for (unsigned i = 0; i < sizeof faults / sizeof *faults; i++)
    sigaction(faults[i], &a, 0);
  for (unsigned i = 0; i < sizeof ignored / sizeof *ignored; i++)
    signal(ignored[i], SIG_IGN);
}

static int only_copy(void) {
  int f = open(QB_FOLDER "/lock", O_RDWR | O_CREAT | O_CLOEXEC, 0666);
  if (f >= 0 && !flock(f, LOCK_EX | LOCK_NB))
    return 1; /* kept open until the end */
  if (f >= 0 && errno == EWOULDBLOCK)
    return 0;
  say("no lock, error %d: going on without", errno);
  return 1;
}

static const char *may_start(void) {
  if (!only_copy())
    return "already running: open your game, or close it and open it again";
  const char *went_wrong = 0;
  marker_boot = (uint64_t)KERNEL_ADDRESS_DATA_BASE; /* random at each start */
  say("kernel at %llx", (unsigned long long)marker_boot);
  switch (marker_look()) {
  case MARKER_NONE:
    break;
  case MARKER_THIS_BOOT:
    return "the last run did not end well: restart the console first. If you did, "
           "delete " QB_FOLDER "/running";
  case MARKER_OLD:
    went_wrong = marker_game;
    break;
  }
  if (!firmware_start(kernel_get_fw_version(), went_wrong) && went_wrong)
    marker_clear();
  if (went_wrong && firmware_allows())
    tell("the last run did not end well, but the console was restarted since: going on");
  /* A new firmware can be looked at without the library. session.c asks for it again. */
  const char *why = store_check();
  static char text[256];
  if (why && firmware_allows()) {
    snprintf(text, sizeof text, "%s. Then send this again", why);
    return text;
  }
  if (why && firmware_look()->state == FIRMWARE_NEW)
    tell("%s. This firmware can be looked at without it", why);
  return 0;
}

int main(void) {
  if (log_open()) {
    tell("can't write to " QB_FOLDER);
    return 1;
  }
  say("START stage %d, firmware %08x, process %d", STAGE, kernel_get_fw_version(), getpid());
  catch_faults();
  const char *why = may_start();
  if (why) {
    tell("%s", why);
    return 1;
  }
  session_stage = STAGE;
  (void)setjmp(next_game);
  log_trim();
  session_run();
}
