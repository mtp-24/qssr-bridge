/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "process.h"
#include "firmware_check.h"
#include "game.h"
#include "log.h"
#include "map.h"
#include "module.h"
#include <dirent.h>
#include <elf.h>
#include <errno.h>
#include <ps5/kernel.h>
#include <ps5/mdbg.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/proc.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <time.h>
#include <unistd.h>

#define CRASHES "/user/devlog/system/sce_coredumps.0" /* <title>_<seconds> */

int sceKernelGetAppInfo(pid_t pid, void *info);
extern const intptr_t KERNEL_ADDRESS_DMAP_BASE;
int kernel_proc_getpaddr(int pid, unsigned long at, unsigned long *physical, unsigned long *len);

enum {
  PAGE = 0x1000,
  PIECE = 0x400,
  APP_INFO_TITLE = 0x10,
  KERNEL_HANDLE = 0x2001,
};

static int game;
static char game_title[TITLE_LEN + 1];
static int exit_queue = -1;
static int64_t opened;

/* ---- finding it ---- */

/* The system's list of programs, or 0. Caller frees. */
static char *program_list(size_t *len) {
  int name[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
  if (sysctl(name, 4, 0, len, 0, 0))
    return 0;
  *len += 0x4000;
  char *list = malloc(*len);
  if (list && sysctl(name, 4, list, len, 0, 0)) {
    free(list);
    return 0;
  }
  return list;
}

static const struct kinfo_proc *next_game(const char **at, const char *end) {
  while (*at < end) {
    const struct kinfo_proc *p = (const struct kinfo_proc *)*at;
    if (!p->ki_structsize)
      return 0;
    *at += p->ki_structsize;
    if (!strcmp(p->ki_comm, "eboot.bin"))
      return p;
  }
  return 0;
}

/* It stays in the list while its memory goes. */
static int is_ending(const struct kinfo_proc *p) {
  return p->ki_stat == SZOMB || p->ki_flag & P_WEXIT;
}

static int title_of(int pid, char title[TITLE_LEN + 1]) {
  uint8_t info[0x100] = {0};
  if (sceKernelGetAppInfo(pid, info))
    return -1;
  memcpy(title, info + APP_INFO_TITLE, TITLE_LEN);
  title[TITLE_LEN] = 0;
  return 0;
}

int process_find(const char *const *titles, char title[TITLE_LEN + 1], char other[TITLE_LEN + 1]) {
  size_t len;
  char *list = program_list(&len);
  int found = 0;
  other[0] = 0;
  if (!list)
    return -1;
  const char *at = list;
  const struct kinfo_proc *p;
  while (!found && (p = next_game(&at, list + len))) {
    char t[TITLE_LEN + 1];
    if (title_of(p->ki_pid, t))
      continue;
    for (int i = 0; titles[i] && !found; i++)
      if (!strcmp(titles[i], t))
        found = p->ki_pid;
    memcpy(found ? title : other, t, sizeof t);
  }
  free(list);
  return found;
}

int process_pid_of(const char *title) {
  size_t len;
  char *list = program_list(&len);
  int found = 0;
  const char *at;
  const struct kinfo_proc *p;
  if (!list)
    return -1;
  at = list;
  while (!found && (p = next_game(&at, list + len))) {
    char t[TITLE_LEN + 1];
    if (!title_of(p->ki_pid, t) && !strcmp(t, title))
      found = p->ki_pid;
  }
  free(list);
  return found;
}

int process_alive(void) {
  size_t len;
  char *list = program_list(&len);
  int alive = 0;
  if (!list)
    return -1;
  const char *at = list;
  const struct kinfo_proc *p;
  while (!alive && (p = next_game(&at, list + len)))
    if (p->ki_pid == game) {
      char t[TITLE_LEN + 1];
      alive = title_of(game, t) ? -1 : !strcmp(t, game_title);
    }
  free(list);
  return alive;
}

/* ---- how it ended ---- */

void process_choose(int pid, const char *title) {
  struct kevent e;
  game = pid;
  strlcpy(game_title, title, sizeof game_title);
  if (exit_queue >= 0)
    close(exit_queue);
  opened = time(0) - 5;
  exit_queue = kqueue();
  EV_SET(&e, (uintptr_t)pid, EVFILT_PROC, EV_ADD, NOTE_EXIT, 0, 0);
  if (exit_queue >= 0 && kevent(exit_queue, &e, 1, 0, 0, 0)) {
    close(exit_queue);
    exit_queue = -1;
  }
}

/* 1 = the console keeps a crash dump of this run, 0 = no, -1 = can't look. The folder and the idea
 * are Leonida Enhanced's. */
static int crash_dump(void) {
  DIR *d = opendir(CRASHES);
  struct dirent *e;
  int found = 0;
  if (!d)
    return errno == ENOENT ? 0 : -1;
  while (!found && (e = readdir(d)))
    found = !strncmp(e->d_name, game_title, TITLE_LEN) && e->d_name[TITLE_LEN] == '_' &&
            atoll(e->d_name + TITLE_LEN + 1) >= opened;
  closedir(d);
  return found;
}

static int is_fault(int status) {
  int s = status & 0x7f ? status & 0x7f : (status >> 8 & 0xff) - 128;
  return s == SIGILL || s == SIGTRAP || s == SIGABRT || s == SIGFPE || s == SIGBUS ||
         s == SIGSEGV || s == SIGSYS;
}

int process_was_closed(void) {
  struct timespec most = {5, 0};
  struct kevent e;
  int status = -1, dump = crash_dump();
  if (exit_queue >= 0) {
    if (kevent(exit_queue, 0, 0, &e, 1, &most) == 1)
      status = (int)e.data;
    close(exit_queue);
    exit_queue = -1;
  }
  if (dump <= 0)
    dump = crash_dump();
  say("the game is gone: exit status 0x%x, crash dump %s", status,
      dump > 0 ? "yes"
      : dump   ? "unknown"
               : "no");
  int error_exit = status && !(status & 0x7f);
  return !dump && status >= 0 && !is_fault(status) && !error_exit;
}

/* ---- its memory ---- */

static uint64_t to_page_end(uint64_t at, uint64_t n) {
  uint64_t k = PAGE - (at & (PAGE - 1));
  return k < n ? k : n;
}

static int data_read(uint64_t at, void *to, size_t n) {
  return mdbg_copyout(game, at, to, n);
}

/* A read that does nothing leaves the opposite of what is looked for. */
static int holds(uint64_t at, const uint8_t *want, size_t n) {
  uint8_t t[PIECE];
  for (size_t i = 0; i < n; i++)
    t[i] = (uint8_t)~want[i];
  return !mdbg_copyout(game, at, t, n) && !memcmp(t, want, n);
}

/* By the kernel's view of physical memory, after checking that it shows the very bytes the game
 * sees there. (The SDK's kernel_proc_copyin writes too much when a block crosses a page.) */
static int write_physical(uint64_t at, const uint8_t *from, size_t n) {
  unsigned long physical = 0, len = 0, again = 0;
  uint8_t a[PIECE], b[PIECE];
  memset(a, 0x00, n);
  memset(b, 0xff, n);
  if (mdbg_copyout(game, at, a, n) || kernel_proc_getpaddr(game, at, &physical, &len) || len < n ||
      kernel_copyout(KERNEL_ADDRESS_DMAP_BASE + physical, b, n) || memcmp(a, b, n))
    return -1;
  if (process_alive() != 1 || kernel_proc_getpaddr(game, at, &again, &len) || again != physical)
    return -1;
  return kernel_copyin(from, KERNEL_ADDRESS_DMAP_BASE + physical, n) ? -1 : 0;
}

/* The debugger's write first: it makes a page the game's own when needed, but it refuses read-only
 * pages. */
static int data_write(uint64_t at, const void *from, size_t n) {
  const uint8_t *p = from;
  while (n) {
    size_t k = to_page_end(at, n);
    if (k > PIECE)
      k = PIECE;
    if (process_alive() != 1)
      return -1;
    if (!holds(at, p, k) && (mdbg_copyin(game, p, at, k) || !holds(at, p, k)) &&
        (write_physical(at, p, k) || !holds(at, p, k)))
      return -1;
    at += k, p += k, n -= k;
  }
  return 0;
}

static int code_access(uint64_t at, uint8_t *b, size_t n, int write, int is_checked) {
  while (n) {
    unsigned long physical = 0, len = 0;
    size_t k = to_page_end(at, n);
    if ((!is_checked && process_alive() != 1) || kernel_proc_getpaddr(game, at, &physical, &len) ||
        !physical)
      return -1;
    intptr_t view = KERNEL_ADDRESS_DMAP_BASE + physical;
    if (write ? kernel_copyin(b, view, k) : kernel_copyout(view, b, k))
      return -1;
    at += k, b += k, n -= k;
  }
  return 0;
}
static int code_read(uint64_t at, void *to, size_t n) {
  return code_access(at, to, n, 0, 0);
}
int process_read_code(uint64_t at, void *to, size_t n) {
  return code_access(at, to, n, 0, 1);
}
static int code_write(uint64_t at, const void *from, size_t n) {
  return code_access(at, (uint8_t *)from, n, 1, 0);
}

const qb_memory process_data = {data_read, data_write};
const qb_memory process_code = {code_read, code_write};

int process_protection(uint64_t at, uint64_t len) {
  return kernel_get_vmem_protection(game, (intptr_t)at, len);
}

/* The system keeps this for a part of the map, not for a page. */
void process_make_executable(uint64_t at, uint64_t len) {
  int now = process_protection(at, len);
  if (now >= 0 && process_alive() == 1)
    kernel_set_vmem_protection(game, (intptr_t)at, len, now | 4);
}

/* The system's list of the game's memory, or 0. Caller frees. */
static uint8_t *memory_map(size_t *len) {
  int name[4] = {CTL_KERN, KERN_PROC, KERN_PROC_VMMAP, game};
  *len = 0;
  if (sysctl(name, 4, 0, len, 0, 0) || !*len)
    return 0;
  *len += *len / 4;
  uint8_t *map = malloc(*len);
  if (map && !sysctl(name, 4, map, len, 0, 0))
    return map;
  free(map);
  return 0;
}
uint32_t process_code_len(void) {
  size_t len;
  uint64_t base = process_base();
  uint8_t *map = base ? memory_map(&len) : 0;
  uint32_t n = map ? map_code_len(map, len, base) : 0;
  free(map);
  return n;
}

long process_stack_left(uint64_t at) {
  size_t len;
  uint8_t *map = memory_map(&len);
  long left = map ? map_room_below(map, len, at) : 0;
  free(map);
  return left;
}

/* ---- what it has loaded ---- */

static uint64_t tables[TAB_COUNT]; /* the main program's */

static int is_kernel(uint64_t p) {
  return p >> 48 == 0xffff;
}
static int is_user(uint64_t p) {
  return p >= 0x10000 && !(p >> 47);
}
static int kernel_read(uint64_t at, void *to, size_t n) {
  return is_kernel(at) ? kernel_copyout((intptr_t)at, to, n) : -1;
}

static uint64_t word(const uint8_t *object, int off) {
  uint64_t v;
  memcpy(&v, object + off, 8);
  return v;
}

static void look_at_path(process_facts *f, const char *path, uint64_t handle, unsigned *needed) {
  static const char *const need[] = {"/libkernel.sprx", "/libSceLibcInternal.sprx",
                                     "/libSceVideoOut.sprx", "/libSceAgcDriver.sprx",
                                     "/libSceAgc.sprx"};
  const char *name = strrchr(path, '/'), *system = strstr(path, "/common/lib/");
  for (int i = 0; name && system && i < 5; i++)
    if (!strcmp(name, need[i]))
      *needed |= 1u << i;
  if (strstr(path, "Mfsr2b")) {
    *(strstr(path, "/qssrbridge/") ? &f->has_our_qssr : &f->has_own_qssr) = 1;
  }
  if (system && handle == KERNEL_HANDLE && path[0] == '/' && system - path > 1 &&
      system - path < (long)sizeof f->system_folder) {
    memcpy(f->system_folder, path + 1, (size_t)(system - path - 1));
    f->system_folder[system - path - 1] = 0;
  }
}

static int look_up(int pid, process_facts *f, int quiet) {
  uint64_t object = 0;
  unsigned needed = 0;
  int n = 0;
  intptr_t proc = kernel_get_proc(pid);
  memset(f, 0, sizeof *f);
  memset(tables, 0, sizeof tables);
  if (!proc || kernel_copyout(proc + PROC_LOADED, &object, 8))
    return -1;
  for (; object && n < 400; n++) {
    uint8_t o[MOD_SIZE];
    char path[128] = "";
    if (kernel_read(object, o, sizeof o))
      return -1;
    uint64_t handle = word(o, MOD_HANDLE), base = word(o, MOD_BASE);
    kernel_read(word(o, MOD_PATH), path, sizeof path - 1);
    if (!quiet)
      say("module %lx at %lx %s", (long)handle, (long)base, path);
    look_at_path(f, path, handle, &needed);
    if (!handle && !f->base && is_user(base)) {
      if (kernel_read(word(o, MOD_TABLES), tables, sizeof tables))
        return -1;
      f->base = base;
      f->imports = (uint32_t)(tables[TAB_IMPORTS_LEN] / sizeof(Elf64_Rela));
    }
    object = word(o, MOD_NEXT);
  }
  f->has_libraries = needed == 31;
  if (!quiet)
    log_note("%d modules, the program at %lx has %u imports", n, (long)f->base, f->imports);
  return f->base ? 0 : -1;
}

int process_look(process_facts *f) {
  return look_up(game, f, 0);
}

int process_look_pid(int pid, process_facts *f) {
  return look_up(pid, f, 1);
}

/* 1 = this entry of the program's list of imports is the function `nid` */
static int is_import(const Elf64_Rela *r, const char *nid) {
  Elf64_Sym s;
  char name[12] = "";
  uint64_t index = ELF64_R_SYM(r->r_info);
  return (index + 1) * sizeof s <= tables[TAB_SYMBOLS_LEN] &&
         !kernel_read(tables[TAB_SYMBOLS] + index * sizeof s, &s, sizeof s) &&
         s.st_name + 11ull <= tables[TAB_NAMES_LEN] &&
         !kernel_read(tables[TAB_NAMES] + s.st_name, name, 11) && !strcmp(name, nid);
}
/* The first entry for the place `off` (0: any place) that holds `nid`: its place, or 0 */
static uint64_t import_place(uint64_t off, const char *nid) {
  Elf64_Rela r[128];
  uint64_t n = tables[TAB_IMPORTS_LEN] / sizeof *r;
  for (uint64_t i = 0; i < n; i += 128) {
    uint64_t k = n - i < 128 ? n - i : 128;
    if (kernel_read(tables[TAB_IMPORTS] + i * sizeof *r, r, k * sizeof *r))
      return 0;
    for (uint64_t j = 0; j < k; j++) {
      if (off && r[j].r_offset != off)
        continue;
      if (is_import(&r[j], nid))
        return r[j].r_offset;
      if (off)
        return 0;
    }
  }
  return 0;
}
int process_import_is(uint32_t off, const char *nid) {
  return off && import_place(off, nid) == off;
}
uint32_t process_import_find(const char *nid) {
  return (uint32_t)import_place(0, nid);
}

static int handle_of(const char *library, uint32_t *handle) {
  if (!strcmp(library, QB_KERNEL)) {
    *handle = KERNEL_HANDLE;
    return 0;
  }
  return kernel_dynlib_handle(game, library, handle);
}
uint64_t process_base(void) {
  uint64_t base = (uint64_t)kernel_dynlib_mapbase_addr(game, 0);
  return is_user(base) ? base : 0;
}
uint64_t process_function(const char *library, const char *nid) {
  uint32_t h;
  return handle_of(library, &h) ? 0 : (uint64_t)kernel_dynlib_resolve(game, h, nid);
}
uint64_t process_library(const char *library) {
  uint32_t h;
  return handle_of(library, &h) ? 0 : (uint64_t)kernel_dynlib_mapbase_addr(game, h);
}
uint64_t process_module(uint32_t handle) {
  return (uint64_t)kernel_dynlib_mapbase_addr(game, handle);
}
uint64_t process_module_function(uint32_t handle, const char *nid) {
  return (uint64_t)kernel_dynlib_resolve(game, handle, nid);
}

/* ---- for a look at a new firmware ---- */

int process_next(int (*is_wanted)(int pid), char title[TITLE_LEN + 1]) {
  size_t len;
  char *list = program_list(&len);
  int found = 0;
  const char *at = list;
  const struct kinfo_proc *p;
  while (list && !found && (p = next_game(&at, list + len)))
    if (!is_ending(p) && is_wanted(p->ki_pid) && !title_of(p->ki_pid, title))
      found = p->ki_pid;
  free(list);
  return found;
}

int process_is_whole(void) {
  size_t len;
  char *list = program_list(&len);
  int whole = 0;
  const char *at = list;
  const struct kinfo_proc *p;
  while (list && !whole && (p = next_game(&at, list + len)))
    whole = p->ki_pid == game && !is_ending(p);
  free(list);
  return whole;
}

uint64_t process_object(void) {
  return process_is_whole() ? (uint64_t)kernel_get_proc(game) : 0;
}
int process_kernel_read(uint64_t at, void *to, size_t n) {
  return kernel_read(at, to, n) ? -1 : 0;
}

/* Is what is mounted on a game's system libraries a copy of one we read? Some tools lay a folder
 * with other files over them ("<above>:/its/path"): such a game still has the system's own. */
static int is_replacing(const char *from) {
  static const char over[] = "<above>:";
  if (!strncmp(from, "/system", 7))
    return 0;
  int is_cut = strlen(from) >= MNAMELEN - 1;
  DIR *d = is_cut || strncmp(from, over, sizeof over - 1) ? 0 : opendir(from + sizeof over - 1);
  if (!d)
    return 1; /* not known: rather another game */
  int found = 0;
  const struct dirent *e;
  while (errno = 0, e = readdir(d))
    found |= firmware_reads(e->d_name);
  found |= errno != 0; /* not read to its end */
  closedir(d);
  return found;
}

int process_describe(char *version, size_t room) {
  char path[64], text[8192] = "";
  snprintf(path, sizeof path, "/user/appmeta/%s/param.json", game_title);
  snprintf(version, room, "not known");
  int f = open(path, O_RDONLY);
  if (f >= 0) {
    ssize_t n = read(f, text, sizeof text - 1);
    text[n > 0 ? n : 0] = 0;
    close(f);
    const char *v = strstr(text, "\"contentVersion\"");
    char number[16];
    if (v && sscanf(v + 16, " : \"%15[0-9.]", number) == 1)
      snprintf(version, room, "%s", number);
  }
  int n = getfsstat(0, 0, MNT_NOWAIT), replaced = 0;
  size_t most = n > 0 ? (size_t)n + 8 : 0;
  struct statfs *all = most ? calloc(most, sizeof *all) : 0;
  n = all ? getfsstat(all, (long)(most * sizeof *all), MNT_NOWAIT) : 0;
  for (int i = 0; i < n; i++)
    if (strstr(all[i].f_mntonname, game_title) && strstr(all[i].f_mntonname, "/common/lib"))
      replaced |= is_replacing(all[i].f_mntfromname);
  free(all);
  return replaced;
}
