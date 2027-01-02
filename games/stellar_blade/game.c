/* Stellar Blade, the payload's side: where to connect.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../payload/pssr1.h"
#include "agent.h"
#include "build_01.014.001.h"
#include "marks_01.014.001.h"
#include "../../build/agents/stellar_blade_01.014.001.h"

#define PSSR(i, name, nid, fn) PSSR1_HOOK(SB_SLOT_PSSR + 8 * (i), name, nid, fn)

/* PSSR1_HOOKS_900 and PSSR1_LAST_HOOKS, but for four functions of our own */
static const qb_hook hooks[] = {
    PSSR(0, "Init", "3WVD91e12ZQ", pssr1_ok),
    PSSR(1, "GetSharedResourcesInitRequirement", "+2KpvixvL6E", pssr1_memory),
    PSSR(2, "CreateSharedResources", "eWoKNeB6V-k", pssr1_create),
    PSSR(3, "ReleaseSharedResources", "jEevBXmagOQ", pssr1_ok),
    PSSR(4, "GetContextBufferRequirement", "ArakEpzsZo0", pssr1_memory),
    PSSR(5, "CreateContext", "gxv3i+MTEzU", pssr1_create),
    PSSR(6, "ReleaseContext", "JaLBe0P3jSU", pssr1_ok),
    PSSR(7, "GetDispatchMfsrPacketSizeInDwords", "AHalTX9wFZY", stellar_packet_size),
    PSSR(8, "GetDispatchMfsrPacket", "RUNLFro+qok", stellar_dispatch),
    PSSR(9, "GetMipmapBias", "GHna9-DvnUk", pssr1_mipmap_bias),
    PSSR(10, "RequestCapture", "GJY0MvuTcs8", pssr1_ok),
    PSSR(11, "(no known name)", "LXq+6mIxpCw", pssr1_ok),
    PSSR(12, "(no known name)", "FSGaTQze0UY", pssr1_ok),
    {"sceSysmoduleLoadModule", SB_SLOT_LOAD_MODULE, "g8cM39EUZ6o", "libSceSysmodule.sprx", 0,
     AT_stellar_load_module, 0},
    {"sceKernelIsTrinityMode", SB_SLOT_IS_PRO, "tU5e3f9gSiU", QB_KERNEL, 0, AT_pssr1_is_pro, 1},
    {"scePadReadState", SB_SLOT_PAD_READ, "YndgXqQVV7c", "libScePad.sprx", 0, AT_stellar_pad_read,
     0},
};
enum { HOOKS = sizeof hooks / sizeof *hooks };

static const qb_check checks[] = {SB_CHECKS};

static void fill_state(void *state, const uint64_t *real) {
  pssr1_fill_state(state, real, HOOKS);
}

const qb_game qb_game_stellar_blade = {
    .name = "Stellar Blade",
    .title = "PPSA13195",
    .other_titles = {"PPSA13196", "PPSA13197", "PPSA13198"},
    .version = SB_VERSION,
    .marks = &sb_to_find,
    .imports = SB_IMPORTS,
    .spare_off = SB_SPARE,
    .image = {agent_text, sizeof agent_text, agent_rodata, sizeof agent_rodata},
    .state_len = sizeof(sb_state),
    .hooks = hooks,
    .nhooks = HOOKS,
    .checks = checks,
    .nchecks = sizeof checks / sizeof *checks,
    .setup_off = 0,
    .fill_state = fill_state,
    .early = 0,
    .tick = pssr1_tick,
};
