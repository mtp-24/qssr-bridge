/* The starter in the spare bytes, as the console has it: many threads read the controller at once,
 * and the memory right behind the spare bytes is not there. Written by an independent reviewer.
 * Each round has memory of its own: the payload writes the starter once in a game, and a thread of
 * the game may still be on its last instructions long after.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "thread.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

enum { GAME_THREADS = 8, PAGE = 0x4000, BEFORE = 64, HANDLE = 7, ANSWER = 42 };
#define DATA ((void *)0x1234)
#define PATH "/qssrbridge/libScePsmlMfsr2b.sprx"

static volatile uint64_t slot; /* the game's import of the controller read */
static volatile int run = 1;
static long reads, wrong;
static int load_seen;

void say(const char *format, ...) {
  (void)format;
}

/* ---- the game ---- */

static int controller_read(int handle, void *data) {
  if (handle != HANDLE || data != DATA)
    __sync_fetch_and_add(&wrong, 1);
  __sync_fetch_and_add(&reads, 1);
  return ANSWER;
}

static void *game_thread(void *none) {
  while (run) {
    int (*read)(int, void *) = (int (*)(int, void *))slot;
    if (read(HANDLE, DATA) != ANSWER)
      __sync_fetch_and_add(&wrong, 1);
  }
  return none;
}

/* ---- the system: a thread's settings are behind one pointer, as on the console ---- */

static int attr_init(void **a) {
  *a = malloc(sizeof(pthread_attr_t));
  return pthread_attr_init(*a);
}
static int attr_stack(void **a, size_t n) {
  return pthread_attr_setstacksize(*a, n);
}
static int attr_end(void **a) {
  int r = pthread_attr_destroy(*a);
  free(*a);
  return r;
}
static int create(pthread_t *id, void **a, void *(*f)(void *), void *with) {
  return pthread_create(id, a ? *a : 0, f, with);
}
static int load(const char *path, uint64_t a, void *b, uint32_t c, void *d, int *started) {
  load_seen = !strcmp(path, PATH) && !a && !b && !c && !d;
  *started = 0;
  return 0x77;
}

/* ---- the payload's way into the game ---- */

static int copy_from(uint64_t at, void *to, size_t n) {
  memcpy(to, (void *)at, n);
  return 0;
}
static int copy_to(uint64_t at, const void *from, size_t n) {
  if (n == 8 && !(at & 7))
    __atomic_store_n((uint64_t *)at, *(const uint64_t *)from, __ATOMIC_SEQ_CST);
  else
    memcpy((void *)at, from, n);
  return 0;
}
static const qb_memory memory = {copy_from, copy_to};
static void wait_less(int ms) {
  usleep((useconds_t)ms * 20);
}

/* 0, or what went wrong */
static const char *one_round(uint64_t spare) {
  static thread_functions f;
  f = (thread_functions){(uint64_t)create,    (uint64_t)pthread_detach, (uint64_t)usleep,
                         (uint64_t)attr_init, (uint64_t)attr_stack,     (uint64_t)attr_end};
  const uint64_t original = (uint64_t)controller_read;
  const char *why = "";
  memset((void *)(spare - BEFORE), 0xa5, BEFORE);
  if (thread_first(&memory, wait_less, spare, (uint64_t)&slot, original, &f, 50, &why))
    return why;
  if (slot != original)
    return "the controller import is not back";
  if (thread_second(&memory, wait_less, spare, &f, 0x80000, &why))
    return why;
  if (thread_end(&memory, wait_less, spare + SPARE_FIRST))
    return "the first thread did not end";
  struct {
    char path[SPARE_PATH_LEN];
    int started;
  } file = {PATH, -1};
  if (write_surely(&memory, spare + SPARE_DATA, &file, sizeof file))
    return "the path can't be written";
  const uint64_t at = spare + SPARE_DATA, args[6] = {at, 0, 0, 0, 0, at + SPARE_PATH_LEN};
  uint64_t handle = 0;
  load_seen = 0;
  if (thread_call(&memory, wait_less, spare + SPARE_SECOND, (uint64_t)load, args, 5000, &handle))
    return "the call was not made";
  copy_from(at, &file, sizeof file);
  if (handle != 0x77 || !load_seen || file.started)
    return "the call had other arguments or another answer";
  if (thread_end(&memory, wait_less, spare + SPARE_SECOND))
    return "the second thread did not end";
  for (int i = 0; i < BEFORE; i++)
    if (((uint8_t *)spare)[i - BEFORE] != 0xa5)
      return "something before the spare bytes was changed";
  return 0;
}

int main(int count, char **arg) {
  const int all = PROT_READ | PROT_WRITE | PROT_EXEC;
  int rounds = count > 1 ? atoi(arg[1]) : 100, failed = 0;
  pthread_t threads[GAME_THREADS];
  slot = (uint64_t)controller_read;
  for (int i = 0; i < GAME_THREADS; i++)
    pthread_create(&threads[i], 0, game_thread, 0);
  for (int i = 0; i < rounds; i++) {
    uint8_t *pages = mmap(0, 2 * PAGE, all, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (pages == MAP_FAILED || mprotect(pages + PAGE, PAGE, PROT_NONE))
      return puts("FAIL no memory"), 1;
    const char *why = one_round((uint64_t)pages + PAGE - QB_SPARE_LEN);
    if (why)
      failed++, printf("FAIL round %d: %s\n", i, why);
  }
  run = 0;
  for (int i = 0; i < GAME_THREADS; i++)
    pthread_join(threads[i], 0);
  printf("%s   starter: %d rounds, %d failed, %ld of %ld controller reads wrong\n",
         failed || wrong ? "FAIL" : "ok", rounds, failed, wrong, reads);
  return failed || wrong;
}
