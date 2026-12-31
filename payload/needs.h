/* The system functions this payload itself calls in the game, all in libkernel. Used by session.c,
 * and looked for on a new firmware by firmware_check.c. SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

#define FN_THREAD_CREATE "OxhIB8LB-PQ"
#define FN_THREAD_DETACH "+U1R4WtXvoc"
#define FN_USLEEP        "1jfXLRVzisc"
#define FN_ATTR_INIT     "wtkt-teR1so"
#define FN_ATTR_STACK    "2Q0z6rnBrTE"
#define FN_ATTR_END      "zHchY8ft5pk"
#define FN_DIRECT_SIZE   "pO96TwzOm5E"
#define FN_LOAD          "wzvqT4UqKX8"
#define FN_AVAILABLE     "C0f7TJcbfac"
#define FN_ALLOCATE      "rTXw65xmLIA"
#define FN_QUERY         "WFcfL2lzido"
#define ALL_OWN_FUNCTIONS                                                                          \
  FN_THREAD_CREATE, FN_THREAD_DETACH, FN_USLEEP, FN_ATTR_INIT, FN_ATTR_STACK, FN_ATTR_END,         \
      FN_DIRECT_SIZE, FN_LOAD, FN_AVAILABLE, FN_ALLOCATE, FN_QUERY
