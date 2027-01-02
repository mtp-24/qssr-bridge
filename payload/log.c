/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "log.h"
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef struct {
  char unused[45];
  char message[3075];
} notification;
int sceKernelSendNotificationRequest(int device, notification *n, size_t size, int blocking);

static int file = -1;

enum { KEPT = 8, TEXT = 256 };
static char kept[KEPT][TEXT];
static unsigned nkept;
enum { NOTES = 16, NOTE_TEXT = 192 };
static char notes[NOTES][NOTE_TEXT];
static unsigned nnotes;

int log_open(void) {
  mkdir(QB_FOLDER, 0777);
  file = open(QB_FOLDER "/log.txt", O_WRONLY | O_CREAT | O_APPEND, 0666);
  return file < 0 ? -1 : 0;
}

void log_trim(void) {
  struct stat s;
  if (!fstat(file, &s) && s.st_size > 2 << 20)
    ftruncate(file, 0);
}

int log_file(void) {
  return file;
}

void say(const char *format, ...) {
  char line[512];
  va_list args;
  va_start(args, format);
  int n = vsnprintf(line, sizeof line - 1, format, args);
  va_end(args);
  if (n < 0)
    return;
  if (n > (int)sizeof line - 2)
    n = sizeof line - 2;
  line[n++] = '\n';
  if (write(file, line, (size_t)n) == n)
    fsync(file); /* a crash of the console must not lose it */
}

void tell(const char *format, ...) {
  static notification n;
  char text[TEXT];
  va_list args;
  va_start(args, format);
  vsnprintf(text, sizeof text, format, args);
  va_end(args);
  say("SHOWN %s", text);
  memcpy(kept[nkept++ % KEPT], text, sizeof text);
  memset(&n, 0, sizeof n);
  snprintf(n.message, sizeof n.message, "QSSR Bridge: %s", text);
  sceKernelSendNotificationRequest(0, &n, sizeof n, 0);
}

const char *log_shown(int back) {
  return back >= 0 && back < KEPT && (unsigned)back < nkept
             ? kept[(nkept - 1 - (unsigned)back) % KEPT]
             : 0;
}

void log_note(const char *format, ...) {
  char line[NOTE_TEXT];
  va_list args;
  va_start(args, format);
  vsnprintf(line, sizeof line, format, args);
  va_end(args);
  say("%s", line);
  memcpy(notes[nnotes++ % NOTES], line, strlen(line) + 1);
}
const char *log_note_line(int back) {
  return back >= 0 && back < NOTES && (unsigned)back < nnotes
             ? notes[(nnotes - 1 - (unsigned)back) % NOTES]
             : 0;
}
void log_note_reset(void) {
  nnotes = 0;
}

void sleep_ms(int ms) {
  usleep((useconds_t)ms * 1000);
}

uint64_t now_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}
