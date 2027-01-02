/* Requiem's switch with a model of the engine request and console policy.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#define QB_BUILD_HEADER "build_backport.h"
#include "../games/resident_evil_requiem/agent.c"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static rq_state state;
qb_state *qb_slot = &state.pssr.common;

int pssr1_pad_read(int handle, void *data) {
  (void)handle;
  (void)data;
  return 0;
}

/* Simulate the engine callbacks, whose bodies are supplied by the executable on the console. */
static _Alignas(8) uint8_t renderer[0x1958], device_parent[16], device[0x870];
static _Alignas(8) uint8_t request_root[16], active_root[16], used_link[16], policy[0x18];
static _Alignas(8) uint8_t request_object[0x10], used_object[0x58], next_used[0x58];
static uint8_t *program;
static int failures;

static void prepare(int native_policy) {
  memset(&state, 0, sizeof state);
  memset(request_object, 0, sizeof request_object);
  memset(used_object, 0, sizeof used_object);
  qb.game = program;
  qb.step = QB_READY;
  qb.pad_reads = 1;
  qb.want = me.wish = 1;
  FIELD(uint8_t *, active_root, 8) = used_object;
  FIELD(uint8_t *, used_link, 8) = used_object;
  FIELD(uint8_t *, request_object, 0) = used_link;
  FIELD(uint8_t *, used_object, USED_REQUEST) = request_root;
  FIELD(uint8_t *, used_object, USED_UPSCALER) = device; /* any live object */
  FIELD(uint32_t, used_object, USED_KIND) = FSR1;
  FIELD(uint32_t, used_object, USED_QUALITY) = 3;
  FIELD(uint8_t, used_object, USED_ENABLED) = 1;
  FIELD(uint8_t, used_object, USED_POLICY) = native_policy;
  FIELD(uint32_t, request_object, ASKED_KIND) = native_policy ? 0 : FSR1;
  FIELD(uint8_t, request_object, ASKED_ENABLED) = !native_policy;
  FIELD(uint32_t, policy, 0x10) = 1;
  FIELD(uint32_t, policy, 0x14) = 3;
}

static void check(int good, const char *message) {
  failures += !good;
  printf("%s Requiem: %s\n", good ? "ok  " : "FAIL", message);
}

int main(void) {
  program = calloc(1, RQ_SPARE + 8);
  if (!program)
    return 1;
  qb.game = program;
  GLOBAL(RQ_RENDERER) = renderer;
  GLOBAL(RQ_UPSCALING) = request_root;
  GLOBAL(RQ_ACTIVE) = active_root;
  FIELD(uint8_t *, renderer, RQ_RENDERER_DEVICE) = device_parent;
  FIELD(uint8_t *, renderer, 0x1950) = policy;
  FIELD(uint8_t *, device_parent, 8) = device;
  FIELD(uint8_t *, request_root, 8) = request_object;
  FIELD(uint32_t, device, 8) = 3840;
  FIELD(uint32_t, device, 0xc) = 2160;

  prepare(1);
  update();
  check(me.phase == REQUESTED && FIELD(uint32_t, request_object, ASKED_KIND) == PSSR &&
            FIELD(uint8_t, request_object, ASKED_ENABLED) &&
            !FIELD(uint8_t, used_object, USED_POLICY),
        "native console selection is suspended for PSSR");
  FIELD(uint32_t, policy, 0x14) = 4;
  update();
  check(me.phase == RESTORING && !qb.want && FIELD(uint8_t, used_object, USED_POLICY) &&
            !FIELD(uint8_t, request_object, ASKED_ENABLED) &&
            !FIELD(uint32_t, request_object, ASKED_KIND) && FIELD(uint32_t, policy, 0x14) == 4,
        "a new console setting takes over without losing its quality");

  prepare(0);
  update();
  FIELD(uint32_t, used_object, USED_KIND) = PSSR;
  qb.pad_reads += WAIT_FRAMES + 1;
  update();
  check(me.phase == RESTORING && !qb.want && me.restore_quality && me.stock_quality == 3 &&
            FIELD(uint32_t, request_object, ASKED_KIND) == FSR1,
        "no QSSR frames restores the original request and remembers the original quality");

  FIELD(uint32_t, used_object, USED_KIND) = FSR1;
  FIELD(uint32_t, used_object, USED_QUALITY) = 0;
  restore_quality();
  check(!me.restore_quality && FIELD(uint32_t, used_object, USED_QUALITY) == 3,
        "the first FSR callback restores the previous quality");
  prepare(0);
  update();
  qb.want = 0;
  update();
  FIELD(uint32_t, used_object, USED_QUALITY) = 5;
  restore_quality();
  check(!me.restore_quality && FIELD(uint32_t, used_object, USED_QUALITY) == 5,
        "the game can supply a new quality during restoration");

  prepare(0);
  update();
  FIELD(uint32_t, request_object, ASKED_KIND) = 7;
  update();
  check(!qb.want && FIELD(uint32_t, request_object, ASKED_KIND) == 7,
        "a later request from the game is preserved");

  prepare(1);
  update();
  FIELD(uint32_t, request_object, ASKED_KIND) = 7;
  update();
  check(!qb.want && !FIELD(uint8_t, used_object, USED_POLICY) &&
            FIELD(uint32_t, request_object, ASKED_KIND) == 7,
        "an explicit game choice takes precedence over the old console policy");

  prepare(1);
  update();
  FIELD(uint8_t *, used_link, 8) = next_used;
  FIELD(uint8_t *, active_root, 8) = next_used;
  FIELD(uint8_t *, next_used, USED_REQUEST) = request_root;
  update();
  check(!qb.want && me.phase == STOCK && !FIELD(uint32_t, next_used, USED_QUALITY),
        "a replacement engine object is left alone");
  check(!FIELD(uint32_t, request_object, ASKED_KIND) &&
            !FIELD(uint8_t, request_object, ASKED_ENABLED),
        "the surviving request is returned to the game");

  prepare(0);
  FIELD(uint32_t, device, 0xc) = 1080;
  update();
  check(me.phase == STOCK && FIELD(uint32_t, request_object, ASKED_KIND) == FSR1,
        "an output below 4K is left alone");
  free(program);
  return failures != 0;
}
