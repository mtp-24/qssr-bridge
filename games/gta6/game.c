/* GTA 6, the payload's side: where to connect, room for QSSR's memory, and the picture threads'
 * stacks. SPDX-License-Identifier: GPL-3.0-or-later */
#include "../../payload/game.h"
#include "../../payload/log.h"
#include "agent.h"
#include "build_01.002.001.h"
#include "haze.h"
#include "marks_01.002.001.h"
#include "../../build/agents/gta6_01.002.001.h"
#include <string.h>

enum { EXECUTE, LAST, AGAIN, SCALES, PAD_READ };

static const qb_hook hooks[] = {
    [EXECUTE] = {"the upscaler's \"make the picture\"", GTA6_UPSCALER_VT_EXECUTE, 0, 0,
                 GTA6_EXECUTE, AT_gta6_execute, 0},
    [LAST] = {"the upscaler's \"last frame's picture\"", GTA6_UPSCALER_VT_LAST, 0, 0, GTA6_LAST,
              AT_gta6_last, 0},
    [AGAIN] = {"the upscaler's \"same picture again\"", GTA6_UPSCALER_VT_AGAIN, 0, 0, GTA6_AGAIN,
               AT_gta6_again, 0},
    [SCALES] = {"the upscaler's \"set the scales\"", GTA6_UPSCALER_VT_SCALES, 0, 0, GTA6_SCALES_AT,
                AT_gta6_scales, 0},
    [PAD_READ] = {"scePadReadState", GTA6_SLOT_PAD_READ, "YndgXqQVV7c", "libScePad.sprx", 0,
                  AT_gta6_pad_read, 0},
};

static void fill_state(void *state, const uint64_t *real) {
  gta6_state *s = state;
  s->common.pad_read = (int (*)(int, void *))real[PAD_READ];
  s->execute = (void *(*)(void *, uint8_t *, const uint8_t *))real[EXECUTE];
  s->last = (uint8_t *(*)(uint8_t *))real[LAST];
  s->again = (void (*)(uint8_t *))real[AGAIN];
}

/* ---- room for QSSR ---- */

/* The pool's size is 0x185c00000; only this byte of it changes. One step is 16 MB. QSSR needs 48 MB
 * and 16 MB stay free; the game itself leaves about 1. The game's code may still be in the
 * console's file cache with the size an older payload of ours gave it: that is known too. */
enum {
  SIZE_BYTE = 3,
  SIZE_STOCK = 0x85,
  SIZE_OURS = SIZE_STOCK - GTA6_POOL_LESS / 16,
  SIZE_LEAST_OURS = SIZE_STOCK - 112 / 16, /* of any build */
  SIZE_MOST_OURS = SIZE_STOCK - 80 / 16,
  PLACES = 10,
};
static const uint32_t size_at[PLACES] = GTA6_POOL_SIZE_AT;

/* 1 = the constant is there, *ours: with our value */
static int is_pool_size(const qb_place *p, uint32_t at, int *ours) {
  static const uint8_t stock[8] = {0, 0, 0xc0, SIZE_STOCK, 1, 0, 0, 0};
  uint8_t b[8];
  if (read_surely(p->code, p->base + at, b, sizeof b))
    return 0;
  *ours = b[SIZE_BYTE] == SIZE_OURS;
  if (b[SIZE_BYTE] >= SIZE_LEAST_OURS && b[SIZE_BYTE] <= SIZE_MOST_OURS)
    b[SIZE_BYTE] = SIZE_STOCK;
  return !memcmp(b, stock, sizeof b);
}

/* ---- the size the game draws at ---- */

/* The function's bytes are changed before the game first asks for it, so that it makes its images
 * only once. They do not stay: the console may keep them for the game's next start, without us.
 * Once our hook answers in the function's place, or if QSSR stays off, the game's own go back. */
static const uint8_t stock_scales[] = GTA6_SCALES_STOCK, our_scales[] = GTA6_SCALES_OURS;
_Static_assert(sizeof stock_scales == sizeof our_scales, "one takes the other's place");

/* 1 = the function is there, *ours: with our numbers */
static int is_scales(const qb_place *p, int *ours) {
  uint8_t b[sizeof our_scales];
  if (read_surely(p->code, p->base + GTA6_SCALES_AT, b, sizeof b))
    return 0;
  *ours = !memcmp(b, our_scales, sizeof b);
  return *ours || !memcmp(b, stock_scales, sizeof b);
}

/* 1 = it was changed, and is not any more */
static int put_scales_back(const qb_place *p) {
  int ours = 0;
  if (!p->base || !is_scales(p, &ours) || !ours)
    return 0;
  if (!write_surely(p->code, p->base + GTA6_SCALES_AT, stock_scales, sizeof stock_scales))
    return 1;
  say("the game's \"set the scales\" could not be put back");
  return 0;
}

/* has the game not made its pool yet, nor asked for the scales? */
static int is_in_time(const qb_place *p) {
  uint64_t pool = 1;
  uint32_t scales[2];
  if (read_surely(p->data, p->base + GTA6_POOL, &pool, 8) || pool ||
      read_surely(p->data, p->base + GTA6_SCALES, scales, 8))
    return 0;
  return !(scales[0] == 0x3f2aaaab && scales[1] == 0x3f2aaaab) && /* 2/3, its own */
         !(scales[0] == 0x3f000000 && scales[1] == 0x3f800000);   /* ours, from the file cache */
}

/* *cached: the game started with our scales, as an earlier start left them */
static int prepare(const qb_place *p, int *cached) {
  static const uint8_t value = SIZE_OURS;
  int done = 0, ours;
  *cached = 0;
  for (int i = 0; i < PLACES; i++) {
    if (!is_pool_size(p, size_at[i], &ours))
      return QB_EARLY_AGAIN; /* not loaded yet, or another version */
    done += ours;
  }
  if (!is_scales(p, cached))
    return QB_EARLY_AGAIN;
  if (done == PLACES && *cached)
    return QB_EARLY_DONE;
  if (!is_in_time(p)) {
    put_scales_back(p);
    return QB_EARLY_TOO_LATE;
  }
  /* The place that makes the pool is the last: stopped anywhere before it, the game only uses less
   * than it has. */
  for (int i = 0; i < PLACES; i++)
    if (write_surely(p->code, p->base + size_at[i] + SIZE_BYTE, &value, 1))
      return QB_EARLY_FAILED;
  if (is_in_time(p) && !*cached &&
      write_surely(p->code, p->base + GTA6_SCALES_AT, our_scales, sizeof our_scales))
    return QB_EARLY_FAILED;
  if (is_in_time(p))
    return QB_EARLY_DONE;
  /* the game was faster: it must not change its size later on, without QSSR */
  put_scales_back(p);
  return QB_EARLY_TOO_LATE;
}

static int early(const qb_place *p) {
  int cached, r = prepare(p, &cached);
  if (r != QB_EARLY_AGAIN && cached) /* said last: writing the log takes time */
    say("the game started with our 1080p code: the console had kept it from an earlier start");
  return r;
}

/* once our hook is in the table, the function's own bytes are not used any more */
static void tidy_scales(const qb_place *p) {
  uint64_t now = 0;
  if (read_surely(p->data, p->base + GTA6_UPSCALER_VT_SCALES, &now, 8) || !now ||
      now == p->base + GTA6_SCALES_AT)
    return;
  if (put_scales_back(p))
    say("1080p is kept by our hook now; the game's own code is back");
}

/* ---- the extra layer ---- */

/* Two of the game's inputs decide what is done for its extra layer: each change is logged, up to a
 * limit. */
static void log_flags(uint32_t flags, int anew) {
  enum { MOST = 60 };
  static uint32_t told, lines;
  if (anew)
    told = lines = 0;
  if (flags == told || lines >= MOST)
    return;
  told = flags;
  say("the game's inputs: extra layer %u, 0x3e %u%s", flags >> 8 & 0xff, flags & 0xff,
      ++lines == MOST ? " (no more of these)" : "");
}

static void log_own_layer(uint32_t n, int anew) {
  static int told;
  if (anew)
    told = 0;
  if (n && !told)
    told = 1, say("the game's own upscaler ran, and we made its extra layer");
}

/* the game asks for its last picture again, as when the map opens: the first times, and any time
 * that none was kept, up to a limit */
static void log_again(uint32_t asked, uint32_t not_saved, int anew) {
  enum { MOST = 20 };
  static uint32_t told, missed, lines;
  if (anew)
    told = missed = lines = 0;
  if (asked == told || lines >= MOST || (lines >= 4 && not_saved == missed))
    return;
  told = asked, missed = not_saved, lines++;
  say("the same picture was asked for %u times, %u of them with none kept", asked, not_saved);
}

/* ---- the picture threads ---- */

/* QSSR needs 96 KB of stack on whichever thread makes the picture. Each is looked up from outside,
 * then allowed. */
static void tick(const qb_place *p, const void *state, long (*stack_left)(uint64_t at)) {
  static uint64_t told[GTA6_THREADS];
  static uint32_t reads;
  const gta6_state *s = state;
  int anew = s->common.pad_reads < reads; /* the game was opened anew */
  if (anew)
    memset(told, 0, sizeof told);
  reads = s->common.pad_reads;
  log_flags(s->flags, anew);
  log_own_layer(s->own_layers, anew);
  log_again(s->asked_again, s->not_saved, anew);
  haze_tick(p, s->made, anew);
  tidy_scales(p);
  for (int i = 0; i < GTA6_THREADS && s->who[i].thread; i++) {
    if (s->who[i].ok == 1 || !s->who[i].stack)
      continue;
    long left = stack_left(s->who[i].stack);
    if (left <= 0)
      continue; /* the map changed while it was read: look again */
    if (told[i] != s->who[i].thread) {
      told[i] = s->who[i].thread;
      say("picture thread %d has %ld KB of stack left", i + 1, left >> 10);
      if (left < GTA6_STACK_NEED + 0x4000)
        tell("QSSR may stay off: one of the game's threads has too little stack");
    }
    uint64_t one = 1;
    if (left >= GTA6_STACK_NEED + 0x4000)
      write_surely(p->data, p->state + (uint64_t)((const char *)&s->who[i].ok - (const char *)s),
                   &one, 8);
  }
}

const qb_game qb_game_gta6 = {
    .name = "GTA 6",
    .title = "PPSA38500",
    .other_titles = {"PPSA01547"},
    .version = GTA6_VERSION,
    .marks = &gta6_to_find,
    .imports = GTA6_IMPORTS,
    .spare_off = GTA6_SPARE,
    .image = {agent_text, sizeof agent_text, agent_rodata, sizeof agent_rodata},
    .state_len = sizeof(gta6_state),
    .sizes = GTA6_SIZES,
    .stock_size = GTA6_STOCK_SIZE,
    .most_size_changes = GTA6_MOST_CHANGES,
    .counts_pictures = 1,
    .hooks = hooks,
    .nhooks = sizeof hooks / sizeof *hooks,
    .setup_off = AT_gta6_setup,
    .fill_state = fill_state,
    .early = early,
    .undo = put_scales_back,
    .tick = tick,
};
