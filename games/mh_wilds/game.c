/* Monster Hunter Wilds, the payload's side: where to connect, and room for QSSR's memory.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../payload/pssr1.h"
#include "agent.h"
#include "build_01.041.040.h"
#include "../../build/agents/mh_wilds_01.041.040.h"

static const qb_hook hooks[] = {
    PSSR1_HOOKS_900(MHW_SLOT_PSSR),
    {"PSSR takes its quality", MHW_PSSR_TAKES_AT, 0, 0, MHW_PSSR_TAKES, AT_mhw_pssr_takes, 0},
    {"FSR 1 takes its quality", MHW_FSR1_TAKES_AT, 0, 0, MHW_FSR1_TAKES, AT_mhw_fsr1_takes, 0},
    {"FSR 2 takes its quality", MHW_FSR2_TAKES_AT, 0, 0, MHW_FSR2_TAKES, AT_mhw_fsr2_takes, 0},
    {"FSR 3 takes its quality", MHW_FSR3_TAKES_AT, 0, 0, MHW_FSR3_TAKES, AT_mhw_fsr3_takes, 0},
    {"sceSysmoduleLoadModule", MHW_SLOT_LOAD_MODULE, "g8cM39EUZ6o", "libSceSysmodule.sprx", 0,
     AT_pssr1_load_module, 0},
    {"sceKernelIsTrinityMode", MHW_SLOT_IS_PRO, "tU5e3f9gSiU", QB_KERNEL, 0, AT_pssr1_is_pro, 1},
    {"scePadReadState", MHW_SLOT_PAD_READ, "YndgXqQVV7c", "libScePad.sprx", 0, AT_mhw_pad_read, 0},
};
enum { HOOKS = sizeof hooks / sizeof *hooks };

static const qb_check checks[] = {MHW_CHECKS};

static void fill_state(void *state, const uint64_t *real) {
  pssr1_fill_state(state, real, HOOKS);
}

/* ---- room for QSSR in the shared pool ---- */

static const uint8_t stock[] = MHW_SHARED_BUDGET_STOCK, ours[] = MHW_SHARED_BUDGET_OURS;
_Static_assert(sizeof stock == 9 && sizeof ours == 9, "one takes the other's place");

static int is_budget(const qb_place *p, int *is_ours) {
  uint8_t b[sizeof ours];
  if (read_surely(p->code, p->base + MHW_SHARED_BUDGET_AT, b, sizeof b))
    return 0;
  *is_ours = !memcmp(b, ours, sizeof b);
  return *is_ours || !memcmp(b, stock, sizeof b);
}
static int is_in_time(const qb_place *p) {
  uint64_t pool = 1, shared_val = 1, renderer = 1, device = 0;
  if (read_surely(p->data, p->base + MHW_POOL, &pool, 8) || pool ||
      read_surely(p->data, p->base + MHW_SHARED_BUDGET_VAL, &shared_val, 8) || shared_val ||
      read_surely(p->data, p->base + MHW_RENDERER, &renderer, 8))
    return 0;
  return !renderer || read_surely(p->data, renderer + MHW_RENDERER_DEVICE, &device, 8) || !device;
}
static int put_back(const qb_place *p) {
  int is_ours = 0;
  if (p->base && is_budget(p, &is_ours) && is_ours &&
      write_surely(p->code, p->base + MHW_SHARED_BUDGET_AT, stock, sizeof stock))
    say("the game's code for its memory could not be put back");
  return 0;
}
static int early(const qb_place *p) {
  int is_ours;
  if (!is_budget(p, &is_ours))
    return QB_EARLY_AGAIN;
  if (!is_in_time(p)) {
    put_back(p);
    return QB_EARLY_TOO_LATE;
  }
  if (!is_ours && write_surely(p->code, p->base + MHW_SHARED_BUDGET_AT, ours, sizeof ours))
    return QB_EARLY_FAILED;
  if (is_in_time(p))
    return QB_EARLY_DONE;
  put_back(p);
  return QB_EARLY_TOO_LATE;
}

/* ---- the log ---- */

static void own_size(const qb_place *p, int anew) {
  static uint32_t last_kind, last_quality;
  static int seen;
  uint64_t at = 0;
  uint32_t kind = 0, quality = 0, change = 1;
  if (anew)
    last_kind = last_quality = 0, seen = 0;
  if (read_surely(p->data, p->base + MHW_UPSCALING, &at, 8) || !at ||
      read_surely(p->data, at + 8, &at, 8) || !at || read_surely(p->data, at, &at, 8) || !at ||
      read_surely(p->data, at + 8, &at, 8) || !at ||
      read_surely(p->data, at + MHW_USED_KIND, &kind, 4) ||
      read_surely(p->data, at + MHW_USED_SCALE, &quality, 4) ||
      read_surely(p->data, at + MHW_USED_CHANGE, &change, 4) || change ||
      (kind != MHW_KIND_FSR1 && kind != MHW_KIND_FSR2 && kind != MHW_KIND_FSR3))
    return;
  if (kind == last_kind && quality + 1 == last_quality) {
    seen = 0;
    return;
  }
  if (++seen < 3)
    return;
  last_kind = kind, last_quality = quality + 1, seen = 0;
  say("the game's own upscaler: kind %u, quality %u", kind, quality);
}

static void tick(const qb_place *p, const void *state, long (*stack_left)(uint64_t at)) {
  static uint32_t reads, no_picture, interfered, width, gave_up;
  static int tidied;
  const mhw_state *s = state;
  int anew = s->pssr.common.pad_reads < reads;
  if (anew)
    no_picture = interfered = width = gave_up = 0, tidied = 0;
  reads = s->pssr.common.pad_reads;
  uint8_t shared = 0;
  own_size(p, anew);
  if (!tidied && !is_in_time(p)) {
    tidied = 1;
    put_back(p);
    read_surely(p->data, p->base + MHW_SHARED_POOL, &shared, 1);
    say("the game's memory: %s", shared ? "one shared pool" : "a pool of its own for graphics");
  }
  if (s->pssr.common.width != width) {
    width = s->pssr.common.width;
    say("drawn at %ux%u", width, s->pssr.common.height);
  }
  if (s->no_picture > no_picture)
    say("QSSR was on and got no picture (%u in a row): the game's own is back", s->no_picture);
  if (s->gave_up > gave_up)
    tell("QSSR got no picture to draw for a long time and went off. Switch it on to try again");
  gave_up = s->gave_up;
  if (s->interfered > interfered)
    say("the game asked for an upscaler itself (%u)", s->interfered);
  no_picture = s->no_picture;
  interfered = s->interfered;
  pssr1_tick(p, state, stack_left);
}

const qb_game qb_game_mh_wilds = {
    .name = "Monster Hunter Wilds",
    .title = "PPSA07862",
    .version = MHW_VERSION,
    .imports = MHW_IMPORTS,
    .spare_off = MHW_SPARE,
    .image = {agent_text, sizeof agent_text, agent_rodata, sizeof agent_rodata},
    .state_len = sizeof(mhw_state),
    .hooks = hooks,
    .nhooks = HOOKS,
    .checks = checks,
    .nchecks = sizeof checks / sizeof *checks,
    .setup_off = 0,
    .starts_off = 0,
    .sizes = MHW_SIZES,
    .fill_state = fill_state,
    .early = early,
    .undo = put_back,
    .tick = tick,
};
