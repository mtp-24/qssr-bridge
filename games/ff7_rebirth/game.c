/* FF7 Rebirth, the payload's side: where to connect.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../payload/pssr1.h"
#include "agent.h"
#include "build_01.080.h"
#include "marks_01.080.h"
#include "../../build/agents/ff7_rebirth_01.080.h"

#define PSSR(i, name, nid, fn) PSSR1_HOOK(FF7R_SLOT_PSSR + 8 * (i), name, nid, fn)

static const qb_hook hooks[] = {
    PSSR1_HOOKS_900(FF7R_SLOT_PSSR),
    PSSR(9, "GetMipmapBias", "GHna9-DvnUk", pssr1_mipmap_bias),
    PSSR(10, "RequestCapture", "GJY0MvuTcs8", pssr1_ok),
    PSSR(11, "(no known name)", "LXq+6mIxpCw", pssr1_ok),
    PSSR(12, "(no known name)", "FSGaTQze0UY", pssr1_ok),
    PSSR1_LAST_HOOKS(FF7R_SLOT_LOAD_MODULE, FF7R_SLOT_IS_PRO, FF7R_SLOT_PAD_READ),
};
enum { HOOKS = sizeof hooks / sizeof *hooks };

static void fill_state(void *state, const uint64_t *real) {
  pssr1_fill_state(state, real, HOOKS);
}

const qb_game qb_game_ff7_rebirth = {
    .name = "FF7 Rebirth",
    .title = "PPSA08668",
    .other_titles = {"PPSA08664", "PPSA08666", "PPSA08670"},
    .version = FF7R_VERSION,
    .imports = FF7R_IMPORTS,
    .spare_off = FF7R_SPARE,
    .image = {agent_text, sizeof agent_text, agent_rodata, sizeof agent_rodata},
    .state_len = sizeof(ff7r_state),
    .hooks = hooks,
    .nhooks = HOOKS,
    .marks = &ff7r_to_find,
    .setup_off = 0,
    .fill_state = fill_state,
    .early = 0,
    .tick = pssr1_tick,
};
