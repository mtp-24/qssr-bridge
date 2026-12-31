/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "settings.h"
#include "../agent/qb_agent.h"
#include "log.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SETTINGS QB_FOLDER "/settings.txt"

enum { ROOM = 8192 };

/* the game's line, or 0 */
static const char *line_of(const char *text, const char *title) {
  size_t n = strlen(title);
  for (const char *l = text; l && *l; l = strchr(l, '\n'), l += l != 0)
    if (!strncmp(l, title, n) && (l[n] == ' ' || l[n] == '\r' || l[n] == '\n' || !l[n]))
      return l;
  return 0;
}

qb_settings settings_find(const char *text, const char *title) {
  qb_settings s = QB_NOT_CHOSEN;
  const char *l = line_of(text, title);
  char line[128];
  if (!l)
    return s;
  snprintf(line, sizeof line, "%.*s", (int)strcspn(l, "\r\n"), l);
  /* the words with a value come first; the game's name after them is only for people */
  char *rest = 0;
  strtok_r(line, " ", &rest);
  for (char *w; (w = strtok_r(0, " ", &rest)) && strchr(w, '=');) {
    if (!strcmp(w, "qssr=on"))
      s.on = 1;
    else if (!strcmp(w, "qssr=off"))
      s.on = 0;
    else if (!strcmp(w, "buttons=on"))
      s.buttons = 1;
    else if (!strcmp(w, "buttons=off"))
      s.buttons = 0;
    else if (!strncmp(w, "sharpness=", 10)) {
      char *end;
      long v = strtol(w + 10, &end, 10);
      if (end != w + 10 && !*end && v >= 0 && v <= 100)
        s.sharpness = (int)(v * QB_SHARPEST / 100);
    } else if (!strncmp(w, "size=", 5)) {
      char *end;
      long v = strtol(w + 5, &end, 10);
      if (end != w + 5 && !*end && v > 0 && v <= 2160)
        s.size = (int)v;
    }
  }
  return s;
}

int settings_put(char *text, size_t room, const char *title, const char *name, qb_settings s) {
  char line[128];
  int n = snprintf(line, sizeof line, "%s", title);
  if (s.on >= 0)
    n += snprintf(line + n, sizeof line - (size_t)n, " qssr=%s", s.on ? "on" : "off");
  if (s.sharpness >= 0)
    n += snprintf(line + n, sizeof line - (size_t)n, " sharpness=%d",
                  s.sharpness * 100 / QB_SHARPEST);
  if (s.size >= 0)
    n += snprintf(line + n, sizeof line - (size_t)n, " size=%d", s.size);
  if (s.buttons >= 0)
    n += snprintf(line + n, sizeof line - (size_t)n, " buttons=%s", s.buttons ? "on" : "off");
  if (n + strlen(name) + 3 > sizeof line)
    return -1;
  n += snprintf(line + n, sizeof line - (size_t)n, " %s\n", name);
  size_t len = strlen(text), old = 0;
  char *at = (char *)line_of(text, title);
  if (at)
    old = strcspn(at, "\n"), old += at[old] == '\n';
  else
    at = text + len;
  int apart = at > text && at[-1] != '\n'; /* a last line that was left open */
  if (len - old + (size_t)n + (size_t)apart + 1 > room)
    return -1;
  memmove(at + apart + n, at + old, len - (size_t)(at - text) - old + 1);
  if (apart)
    *at++ = '\n';
  memcpy(at, line, (size_t)n);
  return 0;
}

/* 0 = read, or there is none yet */
static int read_text(char *text) {
  int f = open(SETTINGS, O_RDONLY);
  text[0] = 0;
  if (f < 0)
    return errno == ENOENT ? 0 : -1;
  size_t n = 0;
  ssize_t k = 0;
  while (n < ROOM && (k = read(f, text + n, ROOM - n)) > 0)
    n += (size_t)k;
  close(f);
  if (k < 0 || n == ROOM || memchr(text, 0, n)) {
    text[0] = 0;
    return -1;
  }
  text[n] = 0;
  return 0;
}

static qb_settings load(const char *title, int quiet) {
  static char text[ROOM];
  if (read_text(text) && !quiet)
    say(SETTINGS " can't be read: the usual settings");
  return settings_find(text, title);
}
qb_settings settings_load(const char *title) {
  return load(title, 0);
}
qb_settings settings_look(const char *title) {
  return load(title, 1);
}

qb_settings settings_merge(qb_settings over, qb_settings s) {
  over.on = s.on < 0 ? over.on : s.on;
  over.sharpness = s.sharpness < 0 ? over.sharpness : s.sharpness;
  over.size = s.size < 0 ? over.size : s.size;
  over.buttons = s.buttons < 0 ? over.buttons : s.buttons;
  return over;
}

int settings_save(const char *title, const char *name, qb_settings s) {
  static char text[ROOM];
  if (read_text(text))
    return -1;
  /* what is not chosen now may have been before, when the file could not be read */
  s = settings_merge(settings_find(text, title), s);
  if (settings_put(text, sizeof text, title, name, s))
    return -1;
  size_t len = strlen(text);
  int f = open(SETTINGS ".part", O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (f < 0)
    return -1;
  int bad = write(f, text, len) != (ssize_t)len || fsync(f);
  bad |= close(f) != 0;
  return bad || rename(SETTINGS ".part", SETTINGS) ? -1 : 0;
}
