/* The payload's side of agent/pssr1.c: the same for every game that uses it.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../agent/pssr1.h"
#include "game.h"
#include "log.h"
#include <string.h>

#define PSSR1_HOOK(slot, name, nid, fn) {"PSSR " name, slot, nid, "libScePsml.sprx", 0, AT_##fn, 0}

/* A game's first hooks: Sony's nine functions, whose import slots are in a row from `at`. In newer
 * games three of them are the "1100" kind. */
#define PSSR1_HOOKS_900(at)                                                                        \
  PSSR1_NINE_HOOKS(at, "", "ArakEpzsZo0", "gxv3i+MTEzU", "RUNLFro+qok", pssr1_dispatch)
#define PSSR1_HOOKS_1100(at)                                                                       \
  PSSR1_NINE_HOOKS(at, "1100", "VGjrQa-WqdU", "fccGInHrj8A", "94iBp3KvIuI", pssr1_dispatch_1100)
#define PSSR1_NINE_HOOKS(at, kind, need, create, packet, dispatch)                                 \
  PSSR1_HOOK((at), "Init", "3WVD91e12ZQ", pssr1_ok),                                               \
      PSSR1_HOOK((at) + 8, "GetSharedResourcesInitRequirement", "+2KpvixvL6E", pssr1_memory),      \
      PSSR1_HOOK((at) + 16, "CreateSharedResources", "eWoKNeB6V-k", pssr1_create),                 \
      PSSR1_HOOK((at) + 24, "ReleaseSharedResources", "jEevBXmagOQ", pssr1_ok),                    \
      PSSR1_HOOK((at) + 32, "GetContextBufferRequirement" kind, need, pssr1_memory),               \
      PSSR1_HOOK((at) + 40, "CreateContext" kind, create, pssr1_create),                           \
      PSSR1_HOOK((at) + 48, "ReleaseContext", "JaLBe0P3jSU", pssr1_ok),                            \
      PSSR1_HOOK((at) + 56, "GetDispatchMfsrPacketSizeInDwords", "AHalTX9wFZY",                    \
                 pssr1_packet_size),                                                               \
      PSSR1_HOOK((at) + 64, "GetDispatchMfsrPacket" kind, packet, dispatch)

/* a game's last three hooks, in this order */
#define PSSR1_LAST_HOOKS(load_module, is_pro, pad_read)                                            \
  {"sceSysmoduleLoadModule",                                                                       \
   load_module,                                                                                    \
   "g8cM39EUZ6o",                                                                                  \
   "libSceSysmodule.sprx",                                                                         \
   0,                                                                                              \
   AT_pssr1_load_module,                                                                           \
   0},                                                                                             \
      {"sceKernelIsTrinityMode", is_pro, "tU5e3f9gSiU", QB_KERNEL, 0, AT_pssr1_is_pro, 1},         \
      {"scePadReadState", pad_read, "YndgXqQVV7c", "libScePad.sprx", 0, AT_pssr1_pad_read, 0}

static inline void pssr1_fill_state(void *state, const uint64_t *real, int nhooks) {
  pssr1_state *s = state;
  s->load_module = (int (*)(uint32_t))real[nhooks - 3];
  s->is_pro = (int (*)(void))real[nhooks - 2];
  s->common.pad_read = (int (*)(int, void *))real[nhooks - 1];
}

/* Logs the two exposure values and the game's resets when they change, at most forty times each. */
static inline void pssr1_tick(const qb_place *p, const void *state,
                              long (*stack_left)(uint64_t at)) {
  static float told[2] = {-1, -1};
  static int times, reset_times;
  static uint32_t reads, resets;
  const pssr1_state *s = state;
  float now[2] = {s->exposure[0], s->exposure[1]};
  (void)p, (void)stack_left;
  if (s->common.pad_reads < reads) /* the game was opened anew */
    times = reset_times = 0, resets = 0, told[0] = told[1] = -1;
  reads = s->common.pad_reads;
  if (s->resets != resets && reset_times < 40) {
    resets = s->resets;
    reset_times++;
    say("the game asked for a fresh start: %u of %u frames", resets, s->common.frames);
  }
  if (!s->common.frames || times >= 40 || !memcmp(now, told, sizeof now))
    return;
  memcpy(told, now, sizeof told);
  times++;
  say("exposure values: %g and %g", (double)now[0], (double)now[1]);
}
