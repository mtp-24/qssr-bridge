/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "marker.h"
#include "log.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define MARKER QB_FOLDER "/running"

uint64_t marker_boot;
char marker_game[64];

marker_kind marker_judge(const char *text, uint64_t boot) {
  unsigned long long then = 0;
  if (sscanf(text, "%llx", &then) != 1 || !then || !boot)
    return MARKER_THIS_BOOT; /* can't tell: the careful answer */
  return then != boot ? MARKER_OLD : MARKER_THIS_BOOT;
}

marker_kind marker_look(void) {
  char text[128] = "";
  int f = open(MARKER, O_RDONLY);
  if (f < 0)
    return errno == ENOENT ? MARKER_NONE : MARKER_THIS_BOOT;
  if (read(f, text, sizeof text - 1) < 0)
    text[0] = 0;
  close(f);
  marker_kind k = marker_judge(text, marker_boot);
  say("marker of an earlier run: %s", text);
  const char *name = strchr(text, ' ');
  snprintf(marker_game, sizeof marker_game, "%s", name ? name + 1 : "");
  return k;
}

int marker_set(const char *game) {
  char text[128];
  int n = snprintf(text, sizeof text, "%llx %s", (unsigned long long)marker_boot, game);
  int f = open(MARKER, O_WRONLY | O_CREAT | O_EXCL, 0666);
  if (f < 0)
    return -1;
  int bad = write(f, text, (size_t)n) != n || fsync(f);
  close(f);
  return bad ? -1 : 0;
}

void marker_clear(void) {
  unlink(MARKER);
}
