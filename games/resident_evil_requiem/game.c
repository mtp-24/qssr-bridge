/* Resident Evil Requiem, the payload's hooks and build checks.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../payload/pssr1.h"
#include "agent.h"
#include "build_backport.h"
#include "marks_backport.h"
#include "../../build/agents/resident_evil_requiem_backport.h"

static const qb_hook hooks[] = {
    PSSR1_HOOKS_1100(RQ_SLOT_PSSR),
    {"PSSR takes its quality", RQ_PSSR_TAKES_AT, 0, 0, RQ_PSSR_TAKES, AT_requiem_pssr_takes, 0},
    {"FSR 1 takes its quality", RQ_FSR1_TAKES_AT, 0, 0, RQ_FSR1_TAKES, AT_requiem_fsr1_takes, 0},
    {"sceSysmoduleLoadModule", RQ_SLOT_MODULE, "g8cM39EUZ6o", "libSceSysmodule.sprx", 0,
     AT_pssr1_load_module, 0},
    {"sceKernelIsTrinityMode", RQ_SLOT_IS_PRO, "tU5e3f9gSiU", QB_KERNEL, 0, AT_pssr1_is_pro, 1},
    {"scePadReadState", RQ_SLOT_PAD, "YndgXqQVV7c", "libScePad.sprx", 0, AT_requiem_pad_read, 0},
};
static const qb_check checks[] = {RQ_CHECKS};

static void fill_state(void *state, const uint64_t *real) {
  pssr1_fill_state(state, real, sizeof hooks / sizeof *hooks);
}

const qb_game qb_game_resident_evil_requiem = {
    .name = "Resident Evil Requiem",
    .title = RQ_TITLE,
    .version = RQ_VERSION,
    .marks = &rq_to_find,
    .imports = RQ_IMPORTS,
    .spare_off = RQ_SPARE,
    .image = {agent_text, sizeof agent_text, agent_rodata, sizeof agent_rodata},
    .state_len = sizeof(rq_state),
    .hooks = hooks,
    .nhooks = sizeof hooks / sizeof *hooks,
    .checks = checks,
    .nchecks = sizeof checks / sizeof *checks,
    .setup_off = 0,  /* controlled from the game's controller reads */
    .starts_off = 1, /* first console test: the player chooses when to switch */
    .fill_state = fill_state,
    .early = 0, /* try the free memory the game leaves by itself */
    .tick = pssr1_tick,
};
