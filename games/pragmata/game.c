/* Pragmata, the payload's side: where to connect, and room for QSSR's memory.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../payload/pssr1.h"
#include "agent.h"
#include "build_01.200.000.h"
#include "marks_01.200.000.h"
#include "../../build/agents/pragmata_01.200.000.h"

static const qb_hook hooks[] = {
    PSSR1_HOOKS_1100(PG_SLOT_PSSR),
    {"PSSR takes its quality", PG_PSSR_TAKES_AT, 0, 0, PG_PSSR_TAKES, AT_pragmata_pssr_takes, 0},
    {"FSR 1 takes its quality", PG_FSR1_TAKES_AT, 0, 0, PG_FSR1_TAKES, AT_pragmata_fsr1_takes, 0},
    {"sceSysmoduleLoadModule", PG_SLOT_LOAD_MODULE, "g8cM39EUZ6o", "libSceSysmodule.sprx", 0,
     AT_pssr1_load_module, 0},
    {"sceKernelIsTrinityMode", PG_SLOT_IS_PRO, "tU5e3f9gSiU", QB_KERNEL, 0, AT_pssr1_is_pro, 1},
    {"scePadReadState", PG_SLOT_PAD_READ, "YndgXqQVV7c", "libScePad.sprx", 0, AT_pragmata_pad_read,
     0},
};
enum { HOOKS = sizeof hooks / sizeof *hooks };

static const qb_check checks[] = {PG_CHECKS};

static void fill_state(void *state, const uint64_t *real) {
  pssr1_fill_state(state, real, HOOKS);
}

/* ---- room for QSSR ---- */

/* QSSR needs 45 MB and 16 MB stay free; the game leaves less than 4 MB. Its own bytes go back as
 * soon as it has used ours: the console may keep them for the game's next start, without us. */
static const uint8_t stock[] = PG_BUDGET_STOCK, ours[] = PG_BUDGET_OURS;
_Static_assert(sizeof stock == 18 && sizeof ours == 18, "one takes the other's place");

/* 1 = that code is there, *is_ours: as we change it */
static int is_budget(const qb_place *p, int *is_ours) {
  uint8_t b[sizeof ours];
  if (read_surely(p->code, p->base + PG_BUDGET_AT, b, sizeof b))
    return 0;
  *is_ours = !memcmp(b, ours, sizeof b);
  return *is_ours || !memcmp(b, stock, sizeof b);
}
/* has the game not made its graphics yet? */
static int is_in_time(const qb_place *p) {
  uint64_t pool = 1, renderer = 1, device = 0;
  if (read_surely(p->data, p->base + PG_POOL, &pool, 8) || pool ||
      read_surely(p->data, p->base + PG_RENDERER, &renderer, 8))
    return 0;
  return !renderer || read_surely(p->data, renderer + PG_RENDERER_DEVICE, &device, 8) || !device;
}

static int put_back(const qb_place *p) {
  int is_ours = 0;
  if (p->base && is_budget(p, &is_ours) && is_ours &&
      write_surely(p->code, p->base + PG_BUDGET_AT, stock, sizeof stock))
    say("the game's code for its memory could not be put back");
  return 0; /* the game only has a little less memory: it may stay open */
}

static int early(const qb_place *p) {
  int is_ours;
  if (!is_budget(p, &is_ours))
    return QB_EARLY_AGAIN; /* not loaded yet, or another version */
  if (!is_in_time(p)) {
    put_back(p);
    return QB_EARLY_TOO_LATE;
  }
  if (!is_ours && write_surely(p->code, p->base + PG_BUDGET_AT, ours, sizeof ours))
    return QB_EARLY_FAILED;
  if (is_in_time(p))
    return QB_EARLY_DONE;
  put_back(p); /* the game was faster */
  return QB_EARLY_TOO_LATE;
}

/* ---- the log ---- */

/* The game's own drawing size, for each of its graphics modes: only read, and told when it changes.
 */
static void own_size(const qb_place *p, int anew) {
  static const float side[] = {1, .76923f, .66667f, .58824f, .5f, .33333f}; /* FSR 1's qualities */
  static uint32_t last;
  static int seen;
  uint64_t at = 0;
  uint32_t kind = 0, quality = 0, change = 1;
  if (anew)
    last = 0, seen = 0;
  if (read_surely(p->data, p->base + PG_UPSCALING, &at, 8) || !at ||
      read_surely(p->data, at + 8, &at, 8) || !at || read_surely(p->data, at, &at, 8) || !at ||
      read_surely(p->data, at + 8, &at, 8) || !at ||
      read_surely(p->data, at + PG_USED_KIND, &kind, 4) ||
      read_surely(p->data, at + PG_USED_SCALE, &quality, 4) ||
      read_surely(p->data, at + PG_USED_CHANGE, &change, 4) || change || kind != PG_KIND_FSR1)
    return;
  if (quality + 1 == last || quality >= sizeof side / sizeof *side) {
    seen = 0;
    return;
  }
  if (++seen < 3) /* a change of mode takes some pictures */
    return;
  last = quality + 1, seen = 0;
  say("the game's own FSR 1: quality %u, %d lines of 2160", quality,
      (int)(2160 * side[quality] + .5f));
}

static void tick(const qb_place *p, const void *state, long (*stack_left)(uint64_t at)) {
  static uint32_t reads, no_picture, interfered, width, gave_up;
  static int tidied;
  const pg_state *s = state;
  int anew = s->pssr.common.pad_reads < reads; /* the game was opened anew */
  if (anew)
    no_picture = interfered = width = gave_up = 0, tidied = 0;
  reads = s->pssr.common.pad_reads;
  uint8_t shared = 0;
  own_size(p, anew);
  if (!tidied && !is_in_time(p)) {
    tidied = 1;
    put_back(p);
    read_surely(p->data, p->base + PG_SHARED_POOL, &shared, 1);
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

const qb_game qb_game_pragmata = {
    .name = "Pragmata",
    .title = "PPSA02530",
    .version = PG_VERSION,
    .marks = &pg_to_find,
    .imports = PG_IMPORTS,
    .spare_off = PG_SPARE,
    .image = {agent_text, sizeof agent_text, agent_rodata, sizeof agent_rodata},
    .state_len = sizeof(pg_state),
    .hooks = hooks,
    .nhooks = HOOKS,
    .checks = checks,
    .nchecks = sizeof checks / sizeof *checks,
    .setup_off = 0,
    .sizes = PG_SIZES, /* about 10 % slower than FSR 1 for much the same picture */
    .fill_state = fill_state,
    .early = early,
    .undo = put_back,
    .tick = tick,
};
