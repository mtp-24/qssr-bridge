/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "store.h"
#include "../core/fself.h"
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

const char *store_check(void) {
  size_t len;
  uint8_t *b = read_all(USER_FILE, &len);
  if (!b)
    return "put your libScePsmlMfsr2b.prx into " QB_FOLDER;
  say_hash(b, len);
  qb_file_kind k = qb_library_identify(b, len);
  free(b);
  switch (k) {
  case QB_FILE_RIGHT:
    return 0;
  case QB_FILE_ENCRYPTED:
    return "your QSSR file is still encrypted: a decrypted one is needed";
  case QB_FILE_MODIFIED:
    return "your QSSR file was changed by a mod: the original is needed";
  default:
    return "your QSSR file is another version than the one this works with";
  }
}

int store_changed(void) {
  static struct stat before;
  struct stat now;
  if (stat(USER_FILE, &now))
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

const char *store_build(const qb_game *g, const uint32_t sdk[2], const char **folder) {
  static char dir[64];
  char path[128], part[128];
  size_t len, room, n = 0;
  const char *why = "the copy of the library can't be written: is there free space?";
  snprintf(dir, sizeof dir, QB_FOLDER "/games/%s", g->title);
  snprintf(path, sizeof path, "%s/" COPY_NAME, dir);
  snprintf(part, sizeof part, QB_FOLDER "/%s.part", g->title);
  mkdir(QB_FOLDER "/games", 0755);
  mkdir(dir, 0755);
  uint8_t *file = read_all(USER_FILE, &len), *out = 0;
  if (!file)
    return "your QSSR file can't be read any more";
  const char *bad = qb_library_identify(file, len) == QB_FILE_RIGHT
                        ? 0
                        : "your QSSR file changed just now: close the game and open it again";
  if (!bad)
    bad = qb_library_place(file, len, &g->image, sdk);
  if (!bad && (room = qb_library_sign(file, len, 0, 0)) && (out = malloc(room)))
    n = qb_library_sign(file, len, out, room);
  if (bad)
    why = bad;
  else if (!n)
    why = "the copy of the library could not be signed";
  else if (!write_all(part, out, n) && !rename(part, path) && same_as(path, out, n))
    why = 0;
  free(out);
  free(file);
  *folder = dir;
  return why;
}
