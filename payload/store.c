/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "store.h"
#include "../core/fself.h"
#include "../core/qssr_library.h"
#include "log.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { TOO_BIG = 16 << 20 };

static uint8_t *read_all(const char *path, size_t *len) {
  struct stat st;
  int f = open(path, O_RDONLY);
  uint8_t *b = 0;
  if (f < 0)
    return 0;
  if (!fstat(f, &st) && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size < TOO_BIG &&
      (b = malloc((size_t)st.st_size))) {
    size_t n = 0;
    ssize_t k;
    *len = (size_t)st.st_size;
    while (n < *len && (k = read(f, b + n, *len - n)) > 0)
      n += (size_t)k;
    if (n != *len) {
      free(b);
      b = 0;
    }
  }
  close(f);
  return b;
}

static void say_hash(const uint8_t *b, size_t len) {
  uint8_t h[32];
  char text[65];
  fself_sha256(b, len, h);
  for (int i = 0; i < 32; i++)
    snprintf(text + 2 * i, 3, "%02x", h[i]);
  say("the user's file: %lu bytes, sha256 %s", (unsigned long)len, text);
}

static const char *user_file(void) {
  return access(USER_FILE, F_OK) && !access(USER_FILE_TOO, F_OK) ? USER_FILE_TOO : USER_FILE;
}

/* Reads and opens it; lib.file is 0 if it is not the right one. */
static qb_file_kind open_library(qb_library *lib, int *is_there, int is_told) {
  size_t len = 0;
  uint8_t *file = read_all(user_file(), &len);
  qb_file_kind kind = QB_FILE_UNKNOWN;
  *lib = (qb_library){.file = malloc(QSSR_FILE_MOST)};
  *is_there = file != 0;
  if (file && is_told)
    say_hash(file, len);
  if (file && lib->file)
    kind = qb_library_open(file, len, lib);
  free(file);
  if (kind == QB_FILE_RIGHT && is_told)
    say("it is QSSR's library of SDK %s", qb_library_sdk(lib));
  if (kind != QB_FILE_RIGHT) {
    free(lib->file);
    lib->file = 0;
  }
  return kind;
}

const char *store_check(void) {
  qb_library lib;
  int is_there;
  qb_file_kind k = open_library(&lib, &is_there, 1);
  free(lib.file);
  if (!is_there)
    return "put your libScePsmlMfsr2b.prx into " QB_FOLDER;
  switch (k) {
  case QB_FILE_RIGHT:
    return 0;
  case QB_FILE_ENCRYPTED:
    return "your QSSR file is still encrypted: a decrypted one is needed";
  case QB_FILE_MODIFIED:
    return "your QSSR file was changed in a way this does not know: another copy is needed";
  default:
    return "the QSSR file in " QB_FOLDER
           " is another version than those this works with, or damaged";
  }
}

int store_changed(void) {
  static struct stat before;
  struct stat now;
  if (stat(user_file(), &now))
    memset(&now, 0, sizeof now);
  int is_new = now.st_size != before.st_size || now.st_mtime != before.st_mtime;
  before = now;
  return is_new;
}

static int write_all(const char *path, const uint8_t *b, size_t len) {
  int f = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0755);
  if (f < 0)
    return -1;
  size_t n = 0;
  ssize_t k;
  while (n < len && (k = write(f, b + n, len - n)) > 0)
    n += (size_t)k;
  int bad = n != len || fsync(f);
  return close(f) || bad ? -1 : 0;
}

static int same_as(const char *path, const uint8_t *b, size_t len) {
  size_t n = 0;
  uint8_t *got = read_all(path, &n);
  int same = got && n == len && !memcmp(got, b, len);
  free(got);
  return same;
}

const char *store_build(const qb_game *g, const uint32_t sdk[2], unsigned stand_ins,
                        const char **folder) {
  static char dir[64];
  char path[128], part[128];
  size_t room, n = 0;
  qb_library lib;
  int is_there;
  const char *why = "the copy of the library can't be written: is there free space?";
  snprintf(dir, sizeof dir, QB_FOLDER "/games/%s", g->title);
  snprintf(path, sizeof path, "%s/" COPY_NAME, dir);
  snprintf(part, sizeof part, QB_FOLDER "/%s.part", g->title);
  mkdir(QB_FOLDER "/games", 0755);
  mkdir(dir, 0755);
  uint8_t *out = 0;
  open_library(&lib, &is_there, 0);
  if (!lib.file)
    return is_there ? "your QSSR file changed just now: close the game and open it again"
                    : "your QSSR file can't be read any more";
  const char *bad = qb_library_place(&lib, &g->image, sdk, stand_ins);
  if (!bad && (room = qb_library_sign(&lib, 0, 0)) && (out = malloc(room)))
    n = qb_library_sign(&lib, out, room);
  if (bad)
    why = bad;
  else if (!n)
    why = "the copy of the library could not be signed";
  else if (!write_all(part, out, n) && !rename(part, path) && same_as(path, out, n))
    why = 0;
  free(out);
  free(lib.file);
  *folder = dir;
  return why;
}
