/* Stellar Blade inside the game. Its Unreal Engine has a plug-in that calls Sony's PSSR 1:
 * agent/pssr1.c answers. Here is how that plug-in is started, and how it takes turns with FSR 2.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "agent.h"
#include "../../agent/unreal.h"
#include QB_BUILD_HEADER

const qssr_size qb_size = QSSR_2160P_FROM_1080P;
const pssr1_facts pssr1_game = {
    .asks_pro = SB_ASKS_PRO,
    .asks_module = SB_ASKS_MODULE,
    .thread_tag = 0, /* this game has no number there: see stellar_pad_read */
    .second = 240,
    .reads_per_picture = 4,
    .memory = 0,
};

#define me              (*(sb_state *)qb_slot)
#define GAME(type, off) (*(type volatile *)(qb.game + (off)))
/* Percent: 1920x1080, since the engine rounds up. The odd number tells ours from the game's. */
#define SIZE 49.99f
enum {
  MAIN_THREAD = 2,
  NOP = (int)0xffff1000,
  REST = 20, /* five pictures */
};

static const struct {
  uint32_t at, is_decimal;
  float ours;
} settings[SB_KEPT] = {
    [SB_KEEP_SIZE] = {SB_SIZE, 1, SIZE},
    [SB_KEEP_SMALLEST] = {SB_SMALLEST, 1, SIZE},
    [SB_KEEP_LARGEST] = {SB_LARGEST, 1, SIZE},
    /* the plug-in's own numbers */
    [SB_KEEP_SAMPLES] = {SB_SAMPLES, 0, 32},
    [SB_KEEP_TEXTURES] = {SB_TEXTURES, 1, -1},
    [SB_KEEP_UPSAMPLING] = {SB_UPSAMPLING, 0, 1},
    [SB_KEEP_SCALE_SAMPLES] = {SB_SCALE_SAMPLES, 0, 0},
    [SB_KEEP_INVERT_X] = {SB_INVERT_X, 0, 0},
    [SB_KEEP_INVERT_Y] = {SB_INVERT_Y, 0, 1},
};

static int is_main_thread(void) {
  int (*thread)(void) = (int (*)(void))(qb.game + SB_THREAD_ID);
  return GAME(uint8_t, SB_MAIN_KNOWN) && thread() == GAME(int32_t, SB_MAIN_ID);
}

/* ---- the engine's settings ---- */

static int is_setting(uint32_t at, const uint8_t *table) {
  uint8_t **object = GAME(uint8_t **, at);
  return object && *object == table && GAME(void *, at + 8);
}
static int all_there(void) {
  const uint8_t *table = me.phase == SB_GAME ? qb.game + SB_WHOLE_VT : (uint8_t *)me.table;
  int good = is_setting(SB_PSSR, table) && is_setting(SB_FSR2, qb.game + SB_WHOLE_VT);
  for (int i = 0; i < SB_KEPT; i++)
    good &= is_setting(settings[i].at,
                       qb.game + (settings[i].is_decimal ? SB_DECIMAL_VT : SB_WHOLE_VT));
  return good;
}
/* the game thread's value */
static int whole(uint32_t at) {
  return *GAME(volatile int32_t *, at + 8);
}
static float number(int i) {
  uint32_t at = settings[i].at;
  return settings[i].is_decimal ? *GAME(volatile float *, at + 8) : (float)whole(at);
}
static volatile uint32_t *flags(uint32_t at) {
  return (volatile uint32_t *)(GAME(uint8_t *, at) + SB_SETTING_FLAGS);
}
static void put(uint32_t at, float v, uint32_t old_flags) {
  me.is_us = 1;
  unreal_put(GAME(void *, at), SB_SETTING_SET, SB_SETTING_FLAGS, SB_SETTING_BY, v, old_flags);
  me.is_us = 0;
}
static void turn(uint32_t upscaler, int on) {
  if (whole(upscaler) != on)
    put(upscaler, (float)on, *flags(upscaler));
  if (whole(upscaler) != on)
    me.stubborn = 1;
}

/* ---- what is kept, and put back ---- */

static void keep(int i) {
  me.kept[i] = number(i);
  me.kept_flags[i] = *flags(settings[i].at);
  me.is_kept[i] = 1;
}
static void put_back(int i, uint32_t flags_then) {
  put(settings[i].at, me.kept[i], flags_then);
  me.is_kept[i] = 0;
}
static int has_our_value(int i) {
  float d = number(i) - settings[i].ours;
  return d < 1e-3f && d > -1e-3f;
}

static void restore(void) {
  for (int i = 0; i < SB_KEPT; i++) {
    if (me.is_kept[i] && has_our_value(i))
      put_back(i, me.kept_flags[i]);
    if (i > SB_KEEP_SAMPLES) /* the others: see below */
      me.is_kept[i] = 0;
  }
}
/* Photo mode notes the number of samples before it says that it comes, and puts it back when it
 * ends. If that was the plug-in's, it comes back while QSSR is off. The same for our size. */
static void look_for_leftovers(void) {
  for (int i = 0; i <= SB_KEEP_SAMPLES; i++)
    if (me.is_kept[i] && has_our_value(i))
      put_back(i, *flags(settings[i].at));
}

/* FSR 2 has the textures at -1, and puts the game's number back at the next picture without it. In
 * a film or while loading there may be none for long. So we leave a number that nobody else uses:
 * when it is gone, the game's own is back. */
#define MARK (-.99f)
static void change_textures(float v) {
  uint32_t at = settings[SB_KEEP_TEXTURES].at;
  put(at, v, *flags(at));
}
static void mark_textures(void) {
  me.marked = has_our_value(SB_KEEP_TEXTURES) && GAME(void *, SB_FSR2_TEXTURES + 8) &&
              whole(SB_FSR2_TEXTURES);
  if (me.marked)
    change_textures(MARK);
}
static int has_mark(void) {
  float d = number(SB_KEEP_TEXTURES) - MARK;
  return me.marked && d < 1e-3f && d > -1e-3f;
}
static void unmark(void) {
  if (has_mark())
    change_textures(settings[SB_KEEP_TEXTURES].ours); /* which is FSR 2's too */
  me.marked = 0;
}

/* QSSR takes 1920x1080 at most. The game may still go below that. */
static void hold_size(void) {
  for (int i = 0; i < SB_KEEP_SIZES; i++) {
    float now = number(i);
    /* no size at all stands for 100 % */
    if (has_our_value(i) || (now < SIZE && (now > 0 || i != SB_KEEP_SIZE)))
      continue;
    keep(i);
    put(settings[i].at, SIZE, me.kept_flags[i]);
    if (!has_our_value(i))
      me.stubborn = 1;
  }
}
/* ---- taking turns: never two upscalers ---- */

static void go(uint32_t phase, uint32_t rest) {
  me.phase = phase;
  me.rest = rest;
  me.waited = 0;
}

/* A new graphics mode notes the settings it finds, to put them back when it ends, so it must find
 * the game's own. Before that it switches both upscalers off. So while QSSR has its turn, the PSSR
 * setting has a table of ours, where only "set" is another: stellar_set. */
static void watch_setting(int on) {
  uint8_t **object = GAME(uint8_t **, SB_PSSR);
  for (int i = 0; on && i < SB_TABLE; i++)
    me.table[i] = GAME(void *, SB_WHOLE_VT + 8 * i);
  if (on)
    me.table[SB_SETTING_SET / 8] = (void *)stellar_set;
  __asm__ volatile("" ::: "memory"); /* other threads may use the table at once */
  *object = on ? (uint8_t *)me.table : qb.game + SB_WHOLE_VT;
}
static void leave(uint32_t rest) {
  unmark();
  restore();
  watch_setting(0);
  go(SB_GAME, rest);
}
int stellar_set(void *setting, const uint16_t *text, uint32_t by, uint64_t tag) {
  if (!me.is_us && me.phase != SB_GAME && is_main_thread()) {
    turn(SB_PSSR, 0);
    leave(REST);
  }
  void *set = GAME(void *, SB_WHOLE_VT + SB_SETTING_SET);
  ((void (*)(void *, const uint16_t *, uint32_t, uint64_t))set)(setting, text, by, tag);
  return 0;
}
static void to_game(void) {
  unmark();
  turn(SB_PSSR, 0);
  turn(SB_FSR2, 0);
  go(SB_TO_GAME, REST);
}

/* As on a Pro, only the mode Balanced has it: there it takes FSR 2's place. In the others the game
 * draws in 4K, and QSSR waits. */
static int is_balanced(void) {
  return GAME(int32_t, SB_WANTS_FSR2) == 1 && !GAME(int32_t, SB_WANTS_PSSR) &&
         GAME(int32_t, SB_COUNTDOWN) < 0;
}

/* On the main thread, at each controller read: before the game sets up its next picture. */
static void take_turns(void) {
  if (!all_there())
    return;
  int balanced = is_balanced(), wanted = me.wish && !me.stubborn;
  if (me.rest)
    me.rest--;
  if (!me.wish || balanced)
    qb.other_size = 0;
  else if (qb.pad_reads % pssr1_game.reads_per_picture == 0)
    qb.other_size++; /* the payload says that QSSR waits */

  if (!balanced && me.phase != SB_GAME) {
    /* another mode was chosen: the game switches the upscalers itself when its countdown is over */
    turn(SB_PSSR, 0);
    leave(REST);
    return;
  }
  switch (me.phase) {
  case SB_GAME:
    look_for_leftovers();
    if (!wanted || !balanced || me.rest || whole(SB_FSR2) != 1 || whole(SB_PSSR))
      return;
    watch_setting(1);
    go(SB_TO_QSSR, REST);
    hold_size();
    turn(SB_FSR2, 0);
    mark_textures();
    return;
  case SB_TO_QSSR:
    if (!wanted || whole(SB_FSR2)) {
      me.interfered = whole(SB_FSR2) != 0;
      to_game();
      return;
    }
    hold_size();
    if (me.rest)
      return;
    if (has_mark() || GAME(uint8_t, SB_NUMBERS_SET)) { /* no picture yet without an upscaler */
      if (++me.waited > pssr1_game.second)
        me.interfered = 1, to_game();
      return;
    }
    me.marked = 0;
    for (int i = SB_KEEP_SIZES; i < SB_KEPT; i++)
      keep(i);
    qb.reset = 1;
    turn(SB_PSSR, 1);
    go(SB_QSSR, 0);
    return;
  case SB_QSSR:
    if (!wanted || whole(SB_FSR2) || whole(SB_PSSR) != 1) {
      me.interfered = wanted;
      to_game();
      return;
    }
    hold_size();
    return;
  default:
    if (whole(SB_FSR2)) { /* too early: the plug-in's numbers are still there.
                           * In Balanced, this version never does it by itself. */
      me.interfered = 1;
      to_game();
      return;
    }
    if (me.rest)
      return;
    /* if the game itself broke in, it may do so again: not at every picture */
    leave(me.interfered ? pssr1_game.second : REST);
    turn(SB_FSR2, 1);
    me.interfered = 0;
  }
}

/* ---- for agent/pssr1.c: the switch is a wish, and the rest is above ---- */

int pssr1_game_setting(void) {
  return !all_there() ? PSSR1_GONE : me.wish ? PSSR1_ON : PSSR1_OFF;
}
int pssr1_game_set(int on) {
  me.wish = on != 0;
  return 0;
}
int pssr1_game_prepare(void) {
  return 0;
}
void pssr1_game_went_off(void) {
}
int pssr1_game_hold(void) {
  return me.stubborn ? -1 : 0;
}

/* The plug-in, found as the program finds it */
static uint8_t *plug_in(void) {
  uint64_t name = 0;
  int result = 0;
  if (!GAME(uint8_t, SB_MODULES_MADE))
    return 0;
  ((void (*)(uint64_t *, const void *, int))(qb.game + SB_NAME))(&name, qb.game + SB_PLUG_IN, 1);
  uint8_t *p = ((uint8_t *(*)(void *, uint64_t, int *))(qb.game + SB_MODULE))(qb.game + SB_MODULES,
                                                                              name, &result);
  return p && *(uint8_t **)p == qb.game + SB_PLUG_IN_VT ? p : 0;
}

int pssr1_game_is_ready(void) {
  return all_there() && !whole(SB_PSSR) && GAME(uint8_t, SB_ASKED_PRO) == 1 &&
         !GAME(uint8_t, SB_IS_PRO) && !GAME(uint8_t, SB_STARTED) && !GAME(void *, SB_RUNNING) &&
         plug_in();
}

/* The game's threads for the graphics look at this answer too, for what only a Pro's chip can do.
 * So it is "yes" for a few instructions only: stellar_load_module takes it back. */
void pssr1_game_start(void) {
  uint8_t *p = plug_in();
  if (!p)
    return;
  GAME(uint8_t, SB_IS_PRO) = 1;
  ((void (*)(void *))(qb.game + SB_START))(p);
  GAME(uint8_t, SB_IS_PRO) = 0;
}

int pssr1_game_is_up(void) {
  uint8_t *second = GAME(uint8_t *, SB_RUNNING);
  return GAME(uint8_t, SB_STARTED) == 1 && second &&
         *(uint8_t **)(second - 8) == qb.game + SB_PLUG_IN_VT;
}

/* ---- our own versions of four of the functions in agent/pssr1.c ---- */

int stellar_load_module(uint32_t id) {
  uint64_t from = (uint64_t)((uint8_t *)__builtin_return_address(0) - qb.game);
  if (!me.pssr.starting || from != SB_ASKS_MODULE)
    return me.pssr.load_module(id);
  GAME(uint8_t, SB_IS_PRO) = 0;
  return 0;
}

/* The plug-in stops the game at any error of these two, so they never tell one. A refused frame is
 * filler; a few of them switch QSSR off. */
int stellar_packet_size(void *context, uint32_t *words) {
  if (pssr1_packet_size(context, words) && words)
    *words = 0;
  return 0;
}
int stellar_dispatch(void *context, const void *packet, const void *parameters) {
  if (!pssr1_dispatch(context, packet, parameters) || !packet)
    return 0;
  const struct {
    uint32_t *at, words;
  } *space = packet;
  if (!space->at || !space->words || space->words > QSSR_FRAME_WORDS)
    return 0;
  for (uint32_t i = 0; i < space->words; i++)
    space->at[i] = (uint32_t)NOP;
  qb_flush(space->at, space->words * 4ull);
  return 0;
}

int stellar_pad_read(int handle, void *data) {
  if (!is_main_thread()) {
    me.pssr.other_threads++;
    return qb.pad_read(handle, data);
  }
  me.main = MAIN_THREAD;
  qb.thread = (const uint8_t *)&me.main;
  int result = pssr1_pad_read(handle, data);
  if (me.pssr.on && !me.pssr.starting)
    take_turns();
  return result;
}
