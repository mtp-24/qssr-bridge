/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The agent has no C library: agent/string.c holds these. */
#pragma once
#include <stddef.h>
void *memset(void *to, int value, size_t n);
void *memcpy(void *to, const void *from, size_t n);
int strcmp(const char *a, const char *b);
