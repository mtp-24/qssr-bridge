/* The settings page (page.html), for a phone or computer on the console's own network. What it
 * shows and changes is menu.c's. Everything works without it. SPDX-License-Identifier:
 * GPL-3.0-or-later */
#pragma once
#include <stddef.h>

#ifndef WEB_PORT /* the tests have their own */
#define WEB_PORT 8716
#endif

/* Sleeps this long and answers whoever asks for the page meanwhile. It never waits for anybody, and
 * may take a moment longer. No thread, no memory taken: a mistake in here would end the payload, so
 * it is small. */
void web_wait(int ms);

extern const unsigned char web_page[];
extern const size_t web_page_len;
