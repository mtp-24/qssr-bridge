/* Silent Hill 2, the payload's side: where to connect. The same for all its versions: each has a
 * game_<version>.c that names its addresses, its agent and QB_GAME, and then includes this.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../payload/pssr1.h"
#include "agent.h"

/* a version's game_<version>.c may define this to its marks before including this file */
#ifndef SH2_MARKS
#define SH2_MARKS 0
#endif

static const qb_hook hooks[] = {
#if SH2_PSSR_KIND == 1100
    PSSR1_HOOKS_1100(SH2_SLOT_PSSR),
#else
    PSSR1_HOOKS_900(SH2_SLOT_PSSR),
#endif
    PSSR1_LAST_HOOKS(SH2_SLOT_LOAD_MODULE, SH2_SLOT_IS_PRO, SH2_SLOT_PAD_READ),
};
enum { HOOKS = sizeof hooks / sizeof *hooks };

static void fill_state(void *state, const uint64_t *real) {
  pssr1_fill_state(state, real, HOOKS);
}

/* also logs what the game itself had set, when QSSR goes on */
static void tick(const qb_place *p, const void *state, long (*stack_left)(uint64_t at)) {
  static uint32_t keeping;
  const sh2_state *s = state;
  if (s->keeping && !keeping)
    say("the game's own: varying size %g, size %g %%, at most %g %%",
        (double)s->kept[SH2_DYNAMIC_RESOLUTION], (double)s->kept[SH2_SCREEN_PERCENTAGE],
        (double)s->kept[SH2_LARGEST]);
  keeping = s->keeping;
  pssr1_tick(p, state, stack_left);
}

const qb_game QB_GAME = {
    .name = "Silent Hill 2",
    .title = "PPSA08709",
    .other_titles = {"PPSA08710"},
    .version = SH2_VERSION,
    .imports = SH2_IMPORTS,
    .spare_off = SH2_SPARE,
    .image = {agent_text, sizeof agent_text, agent_rodata, sizeof agent_rodata},
    .state_len = sizeof(sh2_state),
    .hooks = hooks,
    .nhooks = HOOKS,
    .marks = SH2_MARKS,
    .setup_off = 0,
    .fill_state = fill_state,
    .early = 0,
    .tick = tick,
};
