/* The running game, seen from outside: which one, what it has loaded, its memory. Nothing here
 * attaches to it. process.c is the console's; the tests bring their own. SPDX-License-Identifier:
 * GPL-3.0-or-later */
#pragma once
#include "memory.h"
#include <stdint.h>

enum { TITLE_LEN = 9 };

/* The first running program with one of these title ids (ends with 0). *other: title of a game that
 * is not in the list, or "". Returns its process id, 0 = none, -1 = can't tell. */
int process_find(const char *const *titles, char title[TITLE_LEN + 1], char other[TITLE_LEN + 1]);
/* The process id of the running program with this title, 0 = none, -1 = can't tell. */
int process_pid_of(const char *title);

/* From now on "the game" is this one. */
void process_choose(int pid, const char *title);
int process_alive(void);      /* 1 yes, 0 gone, -1 can't tell */
int process_was_closed(void); /* once gone: 1 = closed, 0 = crashed, or that can't be ruled out */

extern const qb_memory process_data; /* debugger access; read-only pages by the physical view */
extern const qb_memory process_code; /* physical view only: for execute-only code */
/* For reading a lot of it: does not look by itself whether the game still runs. Call
 * process_is_whole() every now and then. */
int process_read_code(uint64_t at, void *to, size_t n);

typedef struct {
  uint64_t base;     /* the program's start */
  uint32_t imports;  /* how many functions it imports */
  int has_libraries; /* all that QSSR needs */
  int has_our_qssr, has_own_qssr;
  char system_folder[32]; /* the randomly named one its system libraries come from */
} process_facts;
int process_look(process_facts *f); /* 0 = done. Reads the loader's list and logs it. */
int process_look_pid(int pid, process_facts *f); /* the same, quiet, for a game not chosen */
uint64_t process_base(void);        /* 0 = not loaded yet */
/* 1 = the program's own list says that this place holds the import `nid` */
int process_import_is(uint32_t off, const char *nid);
uint32_t process_import_find(const char *nid); /* the place that holds this import; 0 = none */
uint32_t process_code_len(void);               /* the program's code, from its start; 0 = unknown */

/* library: "libScePad.sprx" and so on, or QB_KERNEL. 0 = not there */
uint64_t process_function(const char *library, const char *nid);
uint64_t process_library(const char *library);
/* by the handle that loading gave */
uint64_t process_module(uint32_t handle);
uint64_t process_module_function(uint32_t handle, const char *nid);

int process_protection(uint64_t at, uint64_t len); /* 1 read, 2 write, 4 execute; -1 = unknown */
void process_make_executable(uint64_t at, uint64_t len);
/* Readable and writable bytes below here without a gap; 0 = the map can't be read */
long process_stack_left(uint64_t at);

/* For a look at a new firmware: any program that is wanted, 0 = none */
int process_next(int (*is_wanted)(int pid), char title[TITLE_LEN + 1]);
int process_is_whole(void);                               /* 1 = it runs and is not about to end */
uint64_t process_object(void);                            /* the kernel's; 0 = gone */
int process_kernel_read(uint64_t at, void *to, size_t n); /* 0 = done */
/* The game's version as text. 1 = something else is shown to it in the place of system files. */
int process_describe(char *version, size_t room);
