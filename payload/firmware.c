/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "firmware.h"
#include "firmware_check.h"
#include "log.h"
#include "process.h"
#include "version.h"
#include "web.h"
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Where QSSR was seen to work, by us or in a report. */
static const uint16_t known[] = {0x1442};

#define KEPT QB_FOLDER "/firmware.txt"
enum {
  NEEDS_VERSION =
      2, /* one more whenever another answer is possible than before: all is looked at again */
  LOOK_EVERY = 2000,
  MOST_LOOKS = 30, /* at a program without the PS5's graphics library: PS4 games, some homebrew */
  SETTLE = 10000,  /* a game loads its libraries first */
  MOST_UNREADABLE = 5,
  SEEN = 64,
  NO_NOTE = -2,
};

static firmware_facts facts;
static size_t report_len;
static firmware_state told; /* what the player heard of; KNOWN = nothing */
static int is_asked;        /* how QSSR runs here */

/* ---- what is kept ---- */

#define ASKED "asked" /* passed, and the player was asked */

static const char *const words[] = {[FIRMWARE_KNOWN] = "known",
                                    [FIRMWARE_PASSED] = "passed",
                                    [FIRMWARE_NEW] = "looking",
                                    [FIRMWARE_FAILED] = "failed",
                                    [FIRMWARE_STOPPED] = "stopped"};

/* 0 = it is safely written. In one go: a cut file would forget that a try went wrong. */
static int keep(firmware_state s) {
  char head[256];
  int is_new = s == FIRMWARE_NEW; /* what was found before is of another game */
  size_t len = is_new ? 0 : report_len;
  int n = snprintf(head, sizeof head, "%s %d %s %s\n", facts.version, NEEDS_VERSION,
                   s == FIRMWARE_PASSED && is_asked ? ASKED : words[s], is_new ? "" : facts.result);
  int f = open(KEPT ".part", O_WRONLY | O_CREAT | O_TRUNC, 0666);
  int bad = f < 0 || write(f, head, (size_t)n) != n ||
            write(f, facts.report, len) != (ssize_t)len || fsync(f);
  if (f >= 0)
    bad |= close(f) != 0;
  bad = bad || rename(KEPT ".part", KEPT);
  if (bad)
    say("firmware.txt can't be written");
  return bad ? -1 : 0;
}

/* What the file says of this firmware */
static firmware_state kept(void) {
  static char text[sizeof facts.report + 256];
  char version[8] = "", word[12] = "";
  int needs = 0, at = 0, f = open(KEPT, O_RDONLY);
  ssize_t n = f < 0 ? 0 : read(f, text, sizeof text - 1);
  if (f >= 0)
    close(f);
  text[n > 0 ? n : 0] = 0;
  if (sscanf(text, "%7s %d %11s%n", version, &needs, word, &at) != 3 ||
      strcmp(version, facts.version) || needs != NEEDS_VERSION)
    return FIRMWARE_NEW;
  size_t len = strcspn(text + at, "\n");
  snprintf(facts.result, sizeof facts.result, "%.*s", len ? (int)len - 1 : 0, text + at + !!len);
  snprintf(facts.report, sizeof facts.report, "%s", text + at + len + (text[at + (int)len] != 0));
  report_len = strlen(facts.report);
  is_asked = !strcmp(word, ASKED);
  if (is_asked || !strcmp(word, words[FIRMWARE_PASSED]))
    return FIRMWARE_PASSED;
  if (!strcmp(word, words[FIRMWARE_FAILED]))
    return FIRMWARE_FAILED;
  return FIRMWARE_STOPPED; /* in the middle of a look, too */
}

/* ---- the report ---- */

__attribute__((format(printf, 1, 2))) static void note(const char *format, ...) {
  char line[160];
  va_list args;
  va_start(args, format);
  int n = vsnprintf(line, sizeof line, format, args);
  va_end(args);
  if (n < 0)
    return;
  say("firmware: %s", line);
  n = snprintf(facts.report + report_len, sizeof facts.report - report_len, "%s\n", line);
  if (n > 0 && report_len + (size_t)n < sizeof facts.report)
    report_len += (size_t)n;
  facts.report[report_len] = 0; /* what does not fit is in the log */
}
static void conclude(const char *what) {
  snprintf(facts.result, sizeof facts.result, "%s", what);
  note("result: %s", what);
}

/* ---- the look ---- */

static int code_read(uint64_t at, void *to, size_t n) {
  return process_code.read(at, to, n);
}
static const firmware_reader reader = {process_kernel_read, code_read, process_is_whole, note};

static struct {
  int pid, looks;
} seen[SEEN];
static int nseen;
static int *looks_at(int pid) {
  for (int i = 0; i < nseen; i++)
    if (seen[i].pid == pid)
      return &seen[i].looks;
  if (nseen == SEEN)
    return 0;
  seen[nseen].pid = pid;
  seen[nseen].looks = 0;
  return &seen[nseen++].looks;
}
static int is_wanted(int pid) {
  int *looks = looks_at(pid);
  return looks && *looks < MOST_LOOKS;
}

/* Before anything is read: if the console stops, the next start knows. Without that no look. */
static int note_look(void) {
  static int told;
  if (!keep(FIRMWARE_NEW))
    return 0;
  if (!told++)
    tell("this firmware can't be looked at: " QB_FOLDER " can't be written. Is the PS5 full?");
  return -1;
}

/* As firmware_has_graphics(); NO_NOTE = nothing was read */
static int look(void) {
  if (note_look())
    return NO_NOTE;
  uint64_t process = process_object();
  int has = process ? firmware_has_graphics(&reader, process) : 0;
  int is_whole = process_is_whole();
  unlink(KEPT);
  return is_whole ? has : 0;
}

/* 0 = it was looked at */
static int check(const char *title) {
  char version[16];
  int found;
  report_len = 0;
  facts.report[0] = 0;
  if (note_look())
    return -1;
  int is_replaced = process_describe(version, sizeof version);
  note("QSSR Bridge %s, firmware %s, looked at in %s, version %s", QB_VERSION, facts.version, title,
       version);
  uint64_t process = process_object();
  verdict v = process ? firmware_check(&reader, process, &found) : CHECK_CLOSED;
  if (is_replaced && v == CHECK_MISSING) /* the game's files, not the firmware's, may lack it */
    v = CHECK_OWN_LIBRARY;
  unlink(KEPT);
  switch (v) {
  case CHECK_GOOD:
    conclude("all that QSSR needs is there");
    facts.state = FIRMWARE_PASSED;
    break;
  case CHECK_OLD_GRAPHICS:
    conclude(is_replaced ? "this game's graphics library is too old or not known yet; with "
                           "another one QSSR may run"
                         : "the firmware's graphics library is too old or not known yet; QSSR may "
                           "run in backports that bring another one");
    facts.state = FIRMWARE_PASSED;
    break;
  case CHECK_MISSING:
    conclude("something that QSSR needs is missing or different");
    facts.state = FIRMWARE_FAILED;
    break;
  case CHECK_UNREADABLE:
    conclude("this firmware can't be read the usual way");
    facts.state = FIRMWARE_FAILED;
    break;
  case CHECK_OWN_LIBRARY:
    conclude("this game's own system files don't suit QSSR: open another one");
    break;
  case CHECK_NOT_LOADED:
    conclude("this game doesn't use all that is looked at: open another one");
    break;
  case CHECK_CLOSED:
    conclude("the game was closed too early: open it again");
    break;
  }
  if (facts.state != FIRMWARE_NEW)
    keep(facts.state);
  else
    tell("%s", facts.result);
  return 0;
}

/* ---- all of it ---- */

int firmware_start(uint32_t version, const char *went_wrong) {
  int bad = 0;
  memset(&facts, 0, sizeof facts);
  report_len = 0;
  told = FIRMWARE_KNOWN;
  is_asked = 0;
  snprintf(facts.version, sizeof facts.version, "%x.%02x", version >> 24, version >> 16 & 0xff);
  for (unsigned i = 0; i < sizeof known / sizeof *known; i++)
    if (version >> 16 == known[i])
      return 0; /* FIRMWARE_KNOWN */
  facts.state = kept();
  if (went_wrong && facts.state != FIRMWARE_FAILED) {
    facts.state = FIRMWARE_STOPPED;
    if (went_wrong[0])
      snprintf(facts.result, sizeof facts.result, "the last run ended badly in %s", went_wrong);
  }
  if (facts.state == FIRMWARE_STOPPED) {
    if (!facts.result[0])
      snprintf(facts.result, sizeof facts.result, "the console stopped during the look");
    bad = keep(FIRMWARE_STOPPED);
  }
  say("firmware %s: %s, %s", facts.version, words[facts.state], facts.result);
  return bad;
}
const firmware_facts *firmware_look(void) {
  return &facts;
}
int firmware_allows(void) {
  return facts.state == FIRMWARE_KNOWN || facts.state == FIRMWARE_PASSED;
}
const char *firmware_suits_game(unsigned *stand_ins, int *is_certain) {
  static const firmware_reader quiet = {process_kernel_read, code_read, process_is_whole, say};
  verdict v = CHECK_UNREADABLE;
  *stand_ins = 0;
  *is_certain = 0;
  for (int i = 0; i < 5 && (v == CHECK_UNREADABLE || v == CHECK_NOT_LOADED); i++) {
    if (i)
      web_wait(200);
    uint64_t process = process_object();
    v = process ? firmware_check_game(&quiet, process, stand_ins) : CHECK_CLOSED;
    if (v == CHECK_CLOSED && process_alive()) /* only a look at it failed */
      v = CHECK_UNREADABLE;
  }
  if (v == CHECK_GOOD)
    return 0;
  if (v == CHECK_CLOSED)
    return "the game was closed";
  *is_certain = v == CHECK_OLD_GRAPHICS || v == CHECK_MISSING;
  if (v == CHECK_OLD_GRAPHICS)
    return "the graphics library in this game is too old for QSSR, or not known yet. QSSR stays "
           "off";
  if (facts.state == FIRMWARE_KNOWN) { /* it was seen to work here without this look */
    say("the look at this game says %s: going on, as the firmware is known",
        *is_certain ? "that something is missing" : "nothing");
    *is_certain = 0;
    return 0;
  }
  return *is_certain ? "this console lacks functions that QSSR needs. QSSR stays off"
                     : "what the game has loaded can't be read. QSSR stays off";
}
int firmware_asks(void) {
  if (facts.state != FIRMWARE_PASSED || is_asked)
    return 0;
  is_asked = 1;
  keep(facts.state);
  return 1;
}
void firmware_again(void) {
  if (facts.state != FIRMWARE_FAILED && facts.state != FIRMWARE_STOPPED)
    return;
  facts.state = FIRMWARE_NEW;
  told = FIRMWARE_KNOWN;
  is_asked = 0;
  nseen = 0;
  unlink(KEPT);
}

static void tell_state(void) {
  switch (facts.state) {
  case FIRMWARE_NEW:
    tell("firmware %s is new to QSSR Bridge. Save your games, then open a PS5 game: it is "
         "only looked at",
         facts.version);
    break;
  case FIRMWARE_PASSED:
    tell("firmware %s: %s. Close the game. QSSR may run from the next start on", facts.version,
         facts.result);
    break;
  case FIRMWARE_FAILED:
    tell("QSSR stays off: %s. Please report firmware %s on the settings page", facts.result,
         facts.version);
    break;
  case FIRMWARE_STOPPED:
    tell("QSSR stays off: the last try on firmware %s ended badly, or the console was switched off "
         "with a game open. Report it or try again on the settings page",
         facts.version);
    break;
  case FIRMWARE_KNOWN:
    break;
  }
}

void firmware_wait(void) {
  int unreadable = 0;
  while (!firmware_allows()) {
    char title[TITLE_LEN + 1] = "";
    if (facts.state != told)
      tell_state();
    told = facts.state;
    web_wait(LOOK_EVERY);
    int pid = facts.state == FIRMWARE_NEW ? process_next(is_wanted, title) : 0;
    if (!pid)
      continue;
    process_choose(pid, title);
    int has = look();
    if (has == NO_NOTE)
      continue;
    if (has <= 0) {
      ++*looks_at(pid);
      unreadable = has ? unreadable + 1 : 0;
      if (unreadable == MOST_UNREADABLE) {
        conclude("this firmware can't be read the usual way");
        facts.state = FIRMWARE_FAILED;
        keep(facts.state);
        unreadable = 0;
      }
      continue;
    }
    unreadable = 0;
    web_wait(SETTLE);
    for (int i = 0; i < 10 && look() == 1; i++) /* some load a part later */
      web_wait(5000);
    if (!check(title))
      *looks_at(pid) = MOST_LOOKS;
  }
  tell_state();
}
