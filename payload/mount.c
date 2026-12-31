/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/param.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>
#include "mount.h"
#include "log.h"

static char game_folder[64], shown_at[96];
static int made, mounted;

int mount_find(const char *title, const char *system_folder) {
  DIR *d = opendir("/mnt/sandbox");
  struct dirent *e;
  int n = 0;
  if (!d)
    return -1;
  while ((e = readdir(d))) {
    char p[160];
    struct stat st;
    if (strncmp(e->d_name, title, 9) || e->d_name[9] != '_' || strlen(e->d_name) != 13)
      continue;
    snprintf(p, sizeof p, "/mnt/sandbox/%s/%s", e->d_name, system_folder);
    if (stat(p, &st) || !S_ISDIR(st.st_mode))
      continue;
    n++;
    snprintf(game_folder, sizeof game_folder, "/mnt/sandbox/%s", e->d_name);
  }
  closedir(d);
  say("folder: %d match, %s", n, n ? game_folder : "none");
  return n == 1 ? 0 : -1;
}

int mount_show(const char *from, const char *name) {
  struct statfs fs;
  snprintf(shown_at, sizeof shown_at, "%s/%s", game_folder, name);
  if (mkdir(shown_at,
            0755)) { /* there already = left by a run that went wrong: not ours to guess about */
    say("folder: mkdir %s, errno %d", shown_at, errno);
    return -1;
  }
  made = 1;
  struct iovec iov[] = {
      {(void *)"fstype", 7}, {(void *)"nullfs", 7},
      {(void *)"fspath", 7}, {(void *)shown_at, strlen(shown_at) + 1},
      {(void *)"target", 7}, {(void *)from, strlen(from) + 1},
  };
  if (nmount(iov, 6, MNT_RDONLY)) {
    say("folder: mount failed, errno %d", errno);
    return -1;
  }
  mounted = 1;
  if (statfs(shown_at, &fs) || strcmp(fs.f_mntonname, shown_at) || !(fs.f_flags & MNT_RDONLY)) {
    say("folder: the mount isn't as asked (%s, flags 0x%lx)", fs.f_mntonname, (long)fs.f_flags);
    return -1;
  }
  say("folder: %s shows read-only at %s", from, shown_at);
  return 0;
}

int mount_remove(void) {
  for (int i = 0; mounted && i < 20; i++) {
    if (!unmount(shown_at, 0) || errno == EINVAL || errno == ENOENT)
      mounted = 0; /* gone already counts */
    else
      usleep(250000);
  }
  if (mounted) {
    say("folder: still mounted, errno %d", errno);
    return -1;
  }
  if (made && rmdir(shown_at) && errno != ENOENT) {
    say("folder: rmdir, errno %d", errno);
    return -1;
  }
  if (made)
    say("folder: removed again");
  made = 0;
  return 0;
}

int mount_drop(void) {
  if (!mounted)
    return 0;
  return unmount(shown_at, 0) ? -1 : 1;
}
