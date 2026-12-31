/* When may QSSR run on a new firmware? payload/firmware.c with pretend games and a pretend look.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../payload/firmware.h"
#include "../payload/firmware_check.h"
#include "../payload/log.h"
#include "../payload/process.h"
#include "../payload/web.h"
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FILE_KEPT QB_FOLDER "/firmware.txt"
static int bad, now, looks, waits, most_waits, has, whole, replaced;
static verdict answer;
static char last[512];
static jmp_buf out;
static void (*each_wait)(void);

static void check(int good, const char *what) {
  bad += !good;
  printf("%s firmware: %s\n", good ? "ok  " : "FAIL", what);
}
void say(const char *format, ...) {
  (void)format;
}
void tell(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(last, sizeof last, format, args);
  va_end(args);
}
void web_wait(int ms) {
  now += ms;
  if (each_wait)
    each_wait();
  if (++waits > most_waits)
    longjmp(out, 1);
}
static int open_pid; /* the game that is open */
int process_next(int (*is_wanted)(int pid), char title[TITLE_LEN + 1]) {
  if (!open_pid || !is_wanted(open_pid))
    return 0;
  strcpy(title, "PPSA01288");
  return open_pid;
}
void process_choose(int pid, const char *title) {
  (void)pid, (void)title;
}
static int is_blind; /* it runs, but a look at it fails */
int process_alive(void) {
  return whole;
}
int process_is_whole(void) {
  return whole;
}
uint64_t process_object(void) {
  return whole && !is_blind ? 0xffff000000001000 : 0;
}
int process_kernel_read(uint64_t at, void *to, size_t n) {
  (void)at, (void)to, (void)n;
  return -1;
}
int process_describe(char *version, size_t room) {
  snprintf(version, room, "01.013");
  return replaced;
}
static int no_read(uint64_t at, void *to, size_t n) {
  (void)at, (void)to, (void)n;
  return -1;
}
const qb_memory process_code = {.read = no_read};

static int stops_in_look; /* the console, in the middle of reading */
int firmware_has_graphics(const firmware_reader *r, uint64_t process) {
  (void)r, (void)process;
  looks++;
  if (stops_in_look)
    longjmp(out, 2);
  return has;
}
static verdict game_answer;
static int game_looks;
verdict firmware_check_game(const firmware_reader *r, uint64_t process, unsigned *ours) {
  (void)r, (void)process;
  verdict v = ++game_looks < 3 ? CHECK_UNREADABLE : game_answer;
  *ours = v == CHECK_GOOD ? 5 : 0;
  return v;
}
verdict firmware_check(const firmware_reader *r, uint64_t process, int *found) {
  (void)process;
  *found = 0;
  for (int i = 0; i < 200; i++) /* far more than there is room for */
    r->say("a line of the report, number %d, with some length to it", i);
  return answer;
}

/* 0 = QSSR may run, 1 = still waiting after so many waits, 2 = the console stopped */
static int run(int most) {
  waits = 0, most_waits = most;
  int r = setjmp(out);
  if (!r)
    firmware_wait();
  return r;
}
static firmware_state state(void) {
  return firmware_look()->state;
}
static void fresh(uint32_t version) {
  unlink(FILE_KEPT);
  firmware_start(version, 0);
  open_pid = 0, has = 2, whole = 1, replaced = 0, stops_in_look = 0, answer = CHECK_GOOD, looks = 0;
  each_wait = 0;
}
static void closes(void) {
  whole = looks == 0;
}

int main(void) {
  fresh(0x14420000);
  check(state() == FIRMWARE_KNOWN && firmware_allows() && !firmware_asks(), "14.42 is known");
  firmware_start(0x14420000, "GTA 6");
  check(firmware_allows(), "there a bad end changes nothing");

  fresh(0x13000000);
  check(!firmware_allows() && !strcmp(firmware_look()->version, "13.00"), "13.00 is new");
  check(run(50) == 1 && looks == 0 && strstr(last, "is new to QSSR Bridge"), "it waits for a game");
  open_pid = 10;
  check(run(50) == 0 && state() == FIRMWARE_PASSED, "all is there: QSSR may run");
  check(strstr(last, "Close the game") != 0, "but not in the game that is open");
  size_t len = strlen(firmware_look()->report);
  check(len > 1000 && len < sizeof firmware_look()->report, "a long report fits its room");
  static char before[8192];
  strcpy(before, firmware_look()->report);
  firmware_start(0x13000000, 0);
  check(firmware_allows() && !strcmp(before, firmware_look()->report) &&
            !strcmp(firmware_look()->result, "all that QSSR needs is there"),
        "it is kept");
  check(firmware_asks() && !firmware_asks(), "the player is asked once how QSSR runs");
  firmware_start(0x13000000, 0);
  check(firmware_allows() && !firmware_asks(), "and not again after a restart");
  check(!strcmp(before, firmware_look()->report), "the report stays");
  firmware_start(0x13200000, 0);
  check(state() == FIRMWARE_NEW && !firmware_asks(), "but not for another firmware");
  firmware_start(0x13000000, "GTA 6");
  check(state() == FIRMWARE_STOPPED && !firmware_allows(), "after a bad end QSSR stays off");
  check(strstr(firmware_look()->result, "badly in GTA 6") != 0, "and the report names the game");
  firmware_start(0x13000000, 0);
  check(state() == FIRMWARE_STOPPED, "also at the next start");
  open_pid = 11, looks = 0;
  check(run(50) == 1 && looks == 0, "and no game is looked at");
  firmware_again();
  check(run(50) == 0 && firmware_allows(), "until the player asks for another try");
  check(firmware_asks() && !firmware_asks(), "after which there is one more question");
  firmware_again();
  check(firmware_allows(), "a button that is not shown does nothing");

  fresh(0x04030000);
  open_pid = 12, answer = CHECK_MISSING;
  check(run(50) == 1 && state() == FIRMWARE_FAILED && strstr(last, "report"),
        "something is missing");
  firmware_start(0x04030000, 0);
  check(state() == FIRMWARE_FAILED && !firmware_allows(), "that is kept, too");
  firmware_again();
  last[0] = 0, open_pid = 24;
  check(run(50) == 1 && strstr(last, "stays off"), "and told again after another look");

  fresh(0x12400000);
  open_pid = 13, stops_in_look = 1;
  check(run(50) == 2, "(the console stops while it is read)");
  firmware_start(0x12400000, 0);
  check(state() == FIRMWARE_STOPPED, "the next start knows");

  check(strstr(firmware_look()->result, "stopped during the look") != 0, "and says when");
  firmware_again();
  stops_in_look = 0, answer = CHECK_NOT_LOADED, open_pid = 22;
  check(run(50) == 1 && strstr(firmware_look()->result, "open another one"),
        "(a small game first)");
  stops_in_look = 1, open_pid = 23;
  check(run(50) == 2, "(then the console stops)");
  check(firmware_start(0x12400000, 0) == 0 &&
            strstr(firmware_look()->result, "stopped during the look"),
        "the result is not that of the game before");
  check(!firmware_look()->report[0], "nor is the report");
  FILE *f = fopen(FILE_KEPT, "w"); /* a damaged file, and a bad end */
  fclose(f);
  firmware_start(0x12400000, "GTA 6");
  check(state() == FIRMWARE_STOPPED, "a bad end counts without the file, too");

  fresh(0x12400000);
  mkdir(FILE_KEPT ".part", 0777); /* so nothing can be written */
  open_pid = 21;
  check(run(50) == 1 && looks == 0 && strstr(last, "can't be written"), "no note, no look");
  check(firmware_start(0x12400000, "GTA 6") != 0, "a bad end that can't be noted is not forgotten");
  firmware_start(0x12400000, 0);
  rmdir(FILE_KEPT ".part");
  check(run(50) == 0, "and a look once there is room");

  fresh(0x12400000);
  open_pid = 14, answer = CHECK_MISSING, replaced = 1;
  check(run(50) == 1 && state() == FIRMWARE_NEW && strstr(last, "open another one"),
        "what a backport lacks says nothing of the firmware");
  answer = CHECK_GOOD, open_pid = 15;
  check(run(50) == 0, "but one that has all is good enough");

  fresh(0x09000000);
  open_pid = 25, answer = CHECK_OLD_GRAPHICS;
  check(run(50) == 0 && state() == FIRMWARE_PASSED && strstr(last, "backports"),
        "only its graphics library is too old: QSSR may run in some games");
  unsigned ours;
  int sure;
  game_looks = 0, game_answer = CHECK_GOOD;
  check(!firmware_suits_game(&ours, &sure) && ours == 5,
        "a game that has all, read at the third try");
  game_answer = CHECK_OLD_GRAPHICS;
  check(strstr(firmware_suits_game(&ours, &sure), "too old") != 0 && sure,
        "a game that brings nothing newer");
  game_answer = CHECK_UNREADABLE;
  check(firmware_suits_game(&ours, &sure) != 0, "a game that can't be read");
  int from = now;
  firmware_suits_game(&ours, &sure);
  check(now - from >= 800, "it gets time between the tries");
  whole = 0;
  check(strstr(firmware_suits_game(&ours, &sure), "closed") != 0 && !sure, "a game that is gone");

  fresh(0x14420000);
  game_answer = CHECK_UNREADABLE;
  check(!firmware_suits_game(&ours, &sure) && !ours,
        "a known firmware goes on as before, with nothing of ours");
  game_answer = CHECK_OLD_GRAPHICS;
  check(firmware_suits_game(&ours, &sure) != 0, "but not with a library that is too old");
  game_answer = CHECK_MISSING;
  check(!firmware_suits_game(&ours, &sure) && !ours && !sure, "nor does it stay off for less");
  is_blind = 1;
  check(!firmware_suits_game(&ours, &sure), "a failed look is not a closed game");
  is_blind = 0;

  fresh(0x12400000);
  open_pid = 16, each_wait = closes;
  check(run(50) == 1 && state() == FIRMWARE_NEW && strstr(last, "too early"), "closed too early");
  each_wait = 0, whole = 1, open_pid = 17;
  check(run(50) == 0, "opened again");

  fresh(0x12400000);
  open_pid = 18, has = 0;
  check(run(500) == 1 && looks == 30 && state() == FIRMWARE_NEW,
        "a PS4 game is left alone in the end");
  has = -1, open_pid = 19;
  check(run(50) == 1 && state() == FIRMWARE_FAILED && strstr(last, "can't be read"),
        "an unreadable list");
  has = 1, open_pid = 20, answer = CHECK_NOT_LOADED;
  firmware_again();
  check(run(50) == 1 && state() == FIRMWARE_NEW && strstr(last, "open another one"),
        "a small game");
  check(access(FILE_KEPT, F_OK) != 0, "nothing is kept that was not decided");
  unlink(FILE_KEPT);
  return bad != 0;
}
