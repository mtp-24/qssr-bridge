/* The log file, notifications and the clock.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>

#ifndef QB_FOLDER /* the tests have their own */
#define QB_FOLDER "/data/qssr-bridge"
#endif

int log_open(void);
void log_trim(void); /* starts anew when it is long */ /* 0 = done */
int log_file(void);                                    /* its descriptor, for the crash handler */
void say(const char *format, ...) __attribute__((format(printf, 1, 2)));
void tell(const char *format, ...)
    __attribute__((format(printf, 1, 2))); /* on screen, and logged */
/* the last messages: 0 is the newest; 0 if there is none so far back */
const char *log_shown(int back);
/* Game-setup diagnostics: logged, and kept for the report. 0 is the newest. */
void log_note(const char *format, ...) __attribute__((format(printf, 1, 2)));
const char *log_note_line(int back);
void log_note_reset(void);
uint64_t now_ms(void);
void sleep_ms(int ms);
