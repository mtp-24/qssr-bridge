/* Showing one of our folders to the running game, read-only. Follows DOAX3VR2's mount_libs: a file
 * copied into the game's folder once brought the console down, a mount never did.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

/* The game's folder is /mnt/sandbox/<title>_NNN, and holds the randomly named one of its system
 * libraries. Leftovers of earlier launches don't. 0 = found, exactly one. */
int mount_find(const char *title, const char *system_folder);
int mount_show(const char *folder, const char *name); /* 0 = the game sees it as /<name> */
int mount_remove(void); /* 0 = nothing of ours is left there. Never forced: the game may use it */
int mount_drop(
    void); /* for the crash handler, one try: 0 nothing was there, 1 gone, -1 still there */
