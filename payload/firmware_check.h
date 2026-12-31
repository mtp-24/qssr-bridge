/* Does this firmware have what QSSR and this payload need? Looked up in a game that runs. Only
 * reads. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
  int (*kernel)(uint64_t at, void *to, size_t n); /* the system's memory; 0 = done */
  int (*game)(uint64_t at, void *to, size_t n);   /* the game's, code too */
  int (*open)(void);                              /* 1 while the game still runs */
  void (*say)(const char *format, ...) __attribute__((format(printf, 1, 2)));
} firmware_reader;

typedef enum {
  CHECK_CLOSED, /* the game */
  CHECK_GOOD,
  CHECK_OWN_LIBRARY, /* the game's libraries are not the system's: it says nothing */
  CHECK_MISSING,
  CHECK_OLD_GRAPHICS, /* only the system's graphics library lacks something: a backport brings one
                       */
  CHECK_UNREADABLE,
  CHECK_NOT_LOADED, /* the game doesn't use all that is looked at */
} verdict;

/* 1: the program has loaded the graphics library, which PS4 games never do; 2: all the libraries
 * that are looked at; -1: its list of libraries can't be read */
int firmware_has_graphics(const firmware_reader *r, uint64_t process);
/* Is a file of this name one of the libraries that are looked at? */
int firmware_reads(const char *file);
/* May QSSR run in this game, on whatever firmware? By what the game has loaded, its own libraries
 * too. *stand_ins: QB_STAND_IN_... for the functions that ours must stand in for. */
verdict firmware_check_game(const firmware_reader *r, uint64_t process, unsigned *stand_ins);
/* found: how many of QSSR's functions */
verdict firmware_check(const firmware_reader *r, uint64_t process, int *found);
