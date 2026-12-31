/* What the player asks for, by buttons or on the settings page, the same in every game. The
 * buttons: hold L3 (click the left stick), then D-pad Left switches QSSR off and on, Up makes its
 * picture sharper, Down softer, and Right takes the next drawing size. The
 * page can switch the buttons off. SPDX-License-Identifier:
 * GPL-3.0-or-later */
#include "qb_agent.h"

enum {
  L3 = 0x2,
  DPAD = 0xf0,
  DPAD_UP = 0x10,
  DPAD_RIGHT = 0x20,
  DPAD_DOWN = 0x40,
  DPAD_LEFT = 0x80,
  GONE = 60, /* failed reads in a row after which a controller counts as gone */
};

/* The game does not see the D-pad while L3 is held, nor afterwards until it is let go. */
static void hide(uint32_t me, uint32_t *buttons) {
  uint32_t dpad = *buttons & DPAD;
  if (*buttons & L3) {
    qb.hidden = dpad;
    qb.hidden_for = me;
    *buttons &= ~(uint32_t)DPAD;
  } else if (qb.hidden_for == me) {
    qb.hidden &= dpad;
    *buttons &= ~qb.hidden;
  }
}

/* The direction pressed just now, or 0. One press counts once, whichever thread and controller
 * reads it; the next counts after all of them were let go. */
static uint32_t pressed(uint32_t me, uint32_t buttons) {
  uint32_t nobody = 0, to = buttons & DPAD;
  if (!(buttons & L3) || !to) {
    if (qb.held_by == me)
      qb.held_by = 0;
    return 0;
  }
  if (to & (to - 1)) /* two directions: a thumb on its way */
    return 0;
  if (!__atomic_compare_exchange_n(&qb.held_by, &nobody, me, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
    return 0;
  qb.failed_reads = 0;
  return to;
}

/* 1: QSSR is to be switched. Whichever thread comes first does all of a request. */
static int take_request(void) {
  uint64_t whole = qb.request;
  uint32_t r = (uint32_t)whole, before = qb.served;
  if (r == before || (uint32_t)(whole >> 32) != ~r ||
      !__atomic_compare_exchange_n(&qb.served, &before, r, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
    return 0;
  uint32_t on = r & 3, buttons = r >> 2 & 3, sharpness = r >> 4 & 0xf, size = r >> 8 & 0xff;
  if (buttons)
    qb.no_buttons = buttons == 1;
  if (sharpness && sharpness <= QB_SHARPEST + 1)
    qb.sharpness = sharpness - 1;
  if (size && size <= qb.sizes)
    qb.size = size - 1;
  return on && (on == 2) != (qb.want != 0);
}

int qb_switch_pressed(int handle, int result, void *data) {
  uint32_t me = (uint32_t)handle + 1;
  if (qb.step != QB_READY)
    return 0;
  if (take_request())
    return 1;
  if (qb.no_buttons) {
    qb.held_by = 0, qb.hidden = 0;
    return 0;
  }
  if (result || !data) {
    if (qb.held_by == me && ++qb.failed_reads >= GONE)
      qb.held_by = 0, qb.failed_reads = 0;
    return 0;
  }
  if (qb.held_by == me)
    qb.failed_reads = 0;
  uint32_t to = pressed(me, *(uint32_t *)data);
  hide(me, data);
  if (to == DPAD_UP && qb.sharpness < QB_SHARPEST)
    qb.sharpness++;
  if (to == DPAD_DOWN && qb.sharpness)
    qb.sharpness--;
  if (to == DPAD_UP || to == DPAD_DOWN)
    qb.sharpness_presses++;
  if (to == DPAD_RIGHT && qb.sizes > 1) {
    qb.size = qb.size + 1 < qb.sizes ? qb.size + 1 : 0;
    qb.size_presses++;
  }
  if (to != DPAD_LEFT)
    return 0;
  qb.presses++;
  return 1;
}

void qb_flip(void) {
  qb.tripped = 0;
  qb.streak = 0;
  qb.want = !qb.want;
}
