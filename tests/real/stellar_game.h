/* A pretend Stellar Blade: its settings, graphics modes, two upscalers and pictures, as read from
 * the program. Beside it runs the same game without QSSR: whenever QSSR is off, both must have the
 * same settings. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../games/stellar_blade/agent.h"
#include "../../games/stellar_blade/build_01.014.001.h"
#include "../../payload/game.h"
#undef qb
#undef me
#include "scenes.h"

extern const qb_game qb_game_stellar_blade;

typedef struct {
  void *table;
  uint64_t other[2];
  uint32_t flags, more[10]; /* 0x18 */
  union {
    float decimal[2];
    int32_t whole[2];
  }; /* 0x44 */
} sb_setting;
_Static_assert(__builtin_offsetof(sb_setting, flags) == SB_SETTING_FLAGS, "layout");
_Static_assert(__builtin_offsetof(sb_setting, whole) == 0x44, "layout");

enum {
  S_SIZE,
  S_SMALLEST,
  S_LARGEST,
  S_TEXTURES,
  S_DECIMALS,
  S_SAMPLES = S_DECIMALS,
  S_UPSAMPLING,
  S_SCALE_SAMPLES,
  S_INVERT_X,
  S_INVERT_Y,
  S_FSR2,
  S_PSSR,
  S_ALL,
  S_NOBODY = 0x20,
  S_BY_MODE = 0x05000000,
  S_BY_CODE = 0x08000000,
  S_BY_MENU = 0x09000000,
};
static const struct {
  const char *name;
  uint32_t at;
  float value;
} sb_known[S_ALL] = {
    {"size", SB_SIZE, 100},
    {"smallest", SB_SMALLEST, 50},
    {"largest", SB_LARGEST, 100},
    {"textures", SB_TEXTURES, -.3f},
    {"samples", SB_SAMPLES, 8},
    {"upsampling", SB_UPSAMPLING, 0},
    {"scale samples", SB_SCALE_SAMPLES, 1},
    {"invert x", SB_INVERT_X, 0},
    {"invert y", SB_INVERT_Y, 0},
    {"FSR 2", SB_FSR2, 0},
    {"PSSR", SB_PSSR, 0},
};

enum { M_GRAPHIC, M_BALANCED, M_PERFORMANCE, M_TRINITY, M_TRINITY_MAX, M_PHOTO, MODES };
/* what a mode's list of settings might say: 0 = nothing. The real numbers are in the game's data */
static const float sb_modes[MODES][S_ALL] = {
    [M_GRAPHIC] = {[S_SMALLEST] = 80, [S_SAMPLES] = 16},
    [M_BALANCED] = {[S_SIZE] = 66.6f, [S_LARGEST] = 90},
    [M_PERFORMANCE] = {[S_SIZE] = 70, [S_LARGEST] = 70, [S_UPSAMPLING] = 1, [S_TEXTURES] = -.5f},
    [M_PHOTO] = {[S_SIZE] = 100},
};

typedef struct {
  sb_setting s[S_ALL];
  float found[S_ALL]; /* what the mode found, to put back when it ends */
  int was_found[S_ALL];
  int fsr2_on;
  float fsr2_found;
  float samples_before_photo;
} sb_world;
static sb_world sb, sb_without; /* the second: the same game without QSSR */
static int sb_mode_now, sb_wrong, sb_locked, sb_countdown_without, sb_wish_without;
static int sb_film, sb_film_fsr2; /* how often FSR 2's setting came on in a film */
static int sb_plain; /* the game's own textures are at -1, and FSR 2 leaves them alone */
static int32_t sb_fsr2_textures;
static int sb_break_in_leaving; /* FSR 2 on by the game while QSSR leaves */
static volatile int sb_says_pro;

static void sb_fail(const char *why) {
  if (!sb_wrong++)
    printf("FAIL the pretend Stellar Blade: %s\n", why);
}
static float sb_get(const sb_world *w, int i) {
  return i < S_DECIMALS ? w->s[i].decimal[0] : (float)w->s[i].whole[0];
}
/* like the engine: somebody less important is refused */
static void sb_set_value(sb_setting *s, int is_decimal, float v, uint32_t by) {
  if (by < (s->flags & 0xff000000) || (sb_locked && s == &sb.s[S_SIZE]))
    return;
  if (is_decimal)
    s->decimal[0] = s->decimal[1] = v;
  else
    s->whole[0] = s->whole[1] = (int32_t)v;
  s->flags = (s->flags & 0xffffff) | by;
}
static void sb_put(sb_world *w, int i, float v, uint32_t by) {
  sb_set_value(&w->s[i], i < S_DECIMALS, v, by);
}
static void sb_set(sb_setting *s, const uint16_t *text, uint32_t by) {
  char plain[32] = "", *end;
  for (int k = 0; k < 31 && text[k]; k++)
    plain[k] = (char)text[k];
  float v = strtof(plain, &end);
  if (end == plain || *end)
    sb_fail("a setting got something that is no number");
  if (s < sb.s || s >= sb.s + S_ALL)
    sb_fail("something was set that is no setting");
  else
    sb_set_value(s, s - sb.s < S_DECIMALS, v, by);
}
static int32_t *sb_word(uint32_t at) {
  return (int32_t *)(program + at);
}

/* ---- the menu ---- */

static void sb_leave_and_enter(sb_world *w, int mode) {
  sb_put(w, S_FSR2, 0, S_BY_MENU);
  sb_put(w, S_PSSR, 0, S_BY_MENU);
  for (int i = 0; i < S_ALL; i++)
    if (w->was_found[i])
      sb_put(w, i, w->found[i], S_BY_MODE), w->was_found[i] = 0;
  for (int i = 0; i < S_ALL; i++)
    if (sb_modes[mode][i]) {
      w->found[i] = sb_get(w, i), w->was_found[i] = 1;
      sb_put(w, i, sb_modes[mode][i], S_BY_MODE);
    }
}
static void sb_mode(int mode) {
  *sb_word(SB_COUNTDOWN) = sb_countdown_without = 5;
  *sb_word(SB_WANTS_FSR2) = sb_wish_without = mode == M_BALANCED;
  *sb_word(SB_WANTS_PSSR) = 0;
  /* by the object's own table, as the game does */
  void (*set)(void *, const uint16_t *, uint32_t);
  memcpy(&set, (uint8_t *)sb.s[S_PSSR].table + SB_SETTING_SET, 8);
  set(&sb.s[S_PSSR], u"0", S_BY_MENU);
  sb_leave_and_enter(&sb, mode);
  sb_leave_and_enter(&sb_without, mode);
  sb_mode_now = mode;
}
static void sb_photo(int on) {
  for (int k = 0; k < 2; k++) {
    sb_world *w = k ? &sb_without : &sb;
    if (on)
      w->samples_before_photo = sb_get(w, S_SAMPLES);
    sb_put(w, S_SAMPLES, on ? 2 : w->samples_before_photo, S_BY_CODE);
  }
  sb_mode(on ? M_PHOTO : M_BALANCED);
}
enum {
  SB_NOTHING,
  SB_TO_GRAPHIC,
  SB_TO_BALANCED,
  SB_TO_PERFORMANCE,
  SB_TO_PHOTO,
  SB_FROM_PHOTO,
  SB_BREAK_IN, /* FSR 2 on by the game itself */
  SB_LOCK,     /* the size can't be changed any more */
  SB_FILM,     /* no picture is drawn by the engine */
  SB_FILM_END,
};
static void sb_do(int what) {
  int photo = sb_mode_now == M_PHOTO;
  if (what == SB_TO_GRAPHIC && !photo)
    sb_mode(M_GRAPHIC);
  if (what == SB_TO_BALANCED && !photo)
    sb_mode(M_BALANCED);
  if (what == SB_TO_PERFORMANCE && !photo)
    sb_mode(M_PERFORMANCE);
  if (what == SB_TO_PHOTO && sb_mode_now == M_BALANCED)
    sb_photo(1);
  if (what == SB_FROM_PHOTO && photo)
    sb_photo(0);
  if (what == SB_BREAK_IN && sb_mode_now == M_BALANCED)
    sb_put(&sb, S_FSR2, 1, S_BY_MENU);
  if (what == SB_FILM || what == SB_FILM_END)
    sb_film = what == SB_FILM;
  if (what == SB_LOCK) {
    sb_put(&sb, S_SIZE, 66, S_BY_MENU), sb_put(&sb_without, S_SIZE, 66, S_BY_MENU);
    sb_locked = 1;
  }
}

/* ---- a picture ---- */

/* FSR 2's look at its setting: it changes the textures, and puts them back */
static int sb_fsr2(sb_world *w) {
  int on = sb_get(w, S_FSR2) > 0;
  if (on && !w->fsr2_on)
    w->fsr2_found = sb_get(w, S_TEXTURES);
  if (on != w->fsr2_on && sb_fsr2_textures)
    sb_put(w, S_TEXTURES, on ? -1 : w->fsr2_found, S_BY_CODE);
  return w->fsr2_on = on;
}
static volatile uint64_t sb_next; /* by PSSR, width, height: read by another thread */
static volatile long sb_neither, sb_by_fsr2;
/* once for each picture, on the main thread, after its controller reads */
static void sb_tick(void) {
  int32_t *countdown = sb_word(SB_COUNTDOWN);
  if (*countdown > 0) {
    --*countdown;
  } else if (!*countdown) {
    *countdown = -1;
    sb_put(&sb, S_FSR2, (float)*sb_word(SB_WANTS_FSR2), S_BY_MENU);
    sb_put(&sb, S_PSSR, (float)*sb_word(SB_WANTS_PSSR), S_BY_MENU);
  }
  if (sb_countdown_without > 0)
    --sb_countdown_without;
  else if (!sb_countdown_without)
    sb_countdown_without = -1, sb_put(&sb_without, S_FSR2, (float)sb_wish_without, S_BY_MENU);

  static int fsr2_was;
  int fsr2_is = sb_get(&sb, S_FSR2) > 0;
  sb_film_fsr2 += sb_film && fsr2_is && !fsr2_was;
  fsr2_was = fsr2_is;
  if (sb_film) {
    sb_next = 0;
    return;
  }
  int fsr2 = sb_fsr2(&sb), pssr = program[SB_STARTED] == 1 && sb_get(&sb, S_PSSR) > 0;
  sb_fsr2(&sb_without);
  if (fsr2 && pssr)
    sb_fail("two upscalers at once");
  static const int set[] = {S_UPSAMPLING, S_SAMPLES,  S_SCALE_SAMPLES,
                            S_INVERT_X,   S_INVERT_Y, S_TEXTURES};
  static const float to[] = {1, 32, 0, 0, 1, -1};
  if (pssr) {
    for (int i = 0; i < 6; i++) {
      if (!program[SB_NUMBERS_SET])
        sb_put(&sb, set[i], to[i], S_BY_CODE);
      if (sb_get(&sb, set[i]) != to[i])
        sb_fail("the plug-in draws without its numbers");
    }
  }
  program[SB_NUMBERS_SET] = (uint8_t)pssr;
  float size = sb_get(&sb, S_SIZE);
  size = size > 0 ? size : 100;
  /* the engine rounds up */
  uint32_t w = (uint32_t)__builtin_ceilf(38.4f * size), h = (uint32_t)__builtin_ceilf(21.6f * size);
  if (pssr && (w > 1920 || h > 1080 || sb_get(&sb, S_LARGEST) > 50 || sb_get(&sb, S_SMALLEST) > 50))
    sb_fail("it draws more than QSSR takes");
  if (pssr && sb_mode_now != M_BALANCED)
    sb_fail("PSSR in a mode that has none");
  sb_neither += sb_mode_now == M_BALANCED && !fsr2 && !pssr;
  sb_by_fsr2 += fsr2;
  sb_next = (uint64_t)pssr << 32 | w << 16 | h;
}

static void *sb_import(int i) {
  void *fn;
  memcpy(&fn, program + SB_SLOT_PSSR + 8 * i, 8);
  return fn;
}
static uint8_t *sb_block(const ff7r_scene *s, float pre_exposure) {
  uint8_t *b = ff7r_block(s);
  const float near_far[] = {10, 100000}, motion[] = {-.5f * (float)s->w, .5f * (float)s->h, 0, 0};
  const float exposure[] = {pre_exposure, 300};
  memcpy(b + 0xe8, near_far, 8);
  memcpy(b + 0x100, motion, 16);
  memcpy(b + 0x64, exposure, 8);
  return b;
}
/* On the thread that records the picture; 1 = by PSSR. Any error would stop the real game. */
static int sb_picture(int too_large) {
  uint32_t words = 0;
  sb_says_pro += program[SB_IS_PRO] != 0;
  uint64_t next = sb_next;
  if (!(next >> 32))
    return 0;
  if (((int (*)(void *, uint32_t *))sb_import(7))(0, &words))
    sb_fail("an error about the space stops the game");
  struct {
    void *at;
    uint32_t words, zero;
  } packet = {commands, words, 0};
  ff7r_scene s = {next >> 16 & 0xffff, next & 0xffff, .25f, -.25f, 0};
  if (too_large)
    s.w = 2560, s.h = 1440;
  memset(commands, 0xee, QSSR_FRAME_WORDS * 4);
  if (((int (*)(void *, void *, void *))sb_import(8))(0, &packet, sb_block(&s, 1)))
    sb_fail("an error about the frame stops the game");
  for (uint32_t i = 0; too_large && i < words; i++)
    if (commands[i] != 0xffff1000)
      return sb_fail("a refused frame is not filler"), 1;
  return 1;
}

/* ---- the program ---- */

static __thread int sb_is_main;
static int sb_thread_id(void) {
  return sb_is_main ? 77 : 78;
}
static uint8_t *sb_module[0x20];
enum { SB_A_NAME = 0x42000017 };
static void sb_name(uint64_t *out, const uint16_t *text, int one) {
  static const uint16_t right[] = u"SIE_MFSRUpscaler";
  if (one != 1 || memcmp(text, right, sizeof right))
    sb_fail("asked for another name");
  *out = SB_A_NAME;
}
static void *sb_find(void *list, uint64_t name, int *result) {
  if (list != program + SB_MODULES || name != SB_A_NAME || !result || !sb_is_main)
    sb_fail("asked wrongly for the plug-in");
  *result = 0;
  return sb_module;
}
static void sb_started(void *module) {
  uint64_t need[4] = {1, 1, 1, 0}, settings[16] = {0};
  void *object = 0;
  if (module != sb_module || program[SB_STARTED])
    sb_fail("the start-up ran twice, or with a wrong plug-in");
  if (program[SB_IS_PRO])
    sb_fail("it still says it is a Pro after the library was loaded");
  if (((int (*)(void))sb_import(0))() || ((int (*)(void *, void *))sb_import(1))(need, settings) ||
      need[2] || ((int (*)(void **, void *))sb_import(2))(&object, settings) || !object)
    sb_fail("the start-up got no good answers");
  uint8_t *second = (uint8_t *)&sb_module[1];
  memcpy(program + SB_RUNNING, &second, 8);
  program[SB_STARTED] = 1;
}

static void sb_bytes(uint32_t at, const char *bytes, int n) {
  memcpy(program + at, bytes, (size_t)n);
}
static void sb_link(uint32_t at, uint32_t slot) { /* jmp *slot */
  int32_t to = (int32_t)(slot - (at + 6));
  sb_bytes(at, "\xff\x25", 2), memcpy(program + at + 2, &to, 4);
}
static void sb_jump(uint32_t at, void *fn) {
  sb_bytes(at, "\x48\xb8", 2), memcpy(program + at + 2, &fn, 8), sb_bytes(at + 10, "\xff\xe0", 2);
}
/* The real first bytes everywhere, which the payload compares; then our own code, which leads from
 * one of these places to the next as the game's does. */
static void sb_write_code(void) {
  const qb_game *g = &qb_game_stellar_blade;
  for (int i = 0; i < g->nchecks; i++)
    memcpy(program + g->checks[i].off, g->checks[i].bytes, 8);
  /* undo the three pushes, then go */
  sb_bytes(SB_NAME + 8, "\x41\x5e\x41\x5f\x5d", 5), sb_jump(SB_NAME + 13, sb_name);
  sb_bytes(SB_MODULE + 8, "\x41\x5e\x41\x5f\x5d", 5), sb_jump(SB_MODULE + 13, sb_find);
  void *id = sb_thread_id;
  memcpy(program + SB_THREAD_ID + 6 + 0x274c242, &id, 8);
  /* the start-up: keep the argument in rbx, test the two bytes, load the library, go on */
  sb_bytes(SB_START + 8, "\x53\x48\x83\xec\x08\x48\x89\xfb\xeb\x1d", 10);
  sb_bytes(0x2ba2377, "\xc0\x74\x1b\x90\x90\x90\x90", 7);
  sb_bytes(0x2ba2386, "\x0e\xbf\x37\x01\0\0", 6);
  sb_link(0x57ebe40, SB_SLOT_LOAD_MODULE);
  sb_bytes(0x2ba2394, "\x1f\x48\x83\xc4\x08\x5b\x41\x5e\x41\x5f\x5d\xc3", 12);
  sb_bytes(0x2ba23b4, "\x48\x89\xdf\x48\x83\xc4\x08\x5b\x41\x5e\x41\x5f\x5d", 13);
  sb_jump(0x2ba23b4 + 13, sb_started);
}

static void sb_open(int mode) {
  memset(&sb, 0, sizeof sb), memset(&sb_without, 0, sizeof sb_without);
  sb_fsr2_textures = !sb_plain;
  int32_t *option = &sb_fsr2_textures;
  memcpy(program + SB_FSR2_TEXTURES + 8, &option, 8);
  sb_locked = 0, sb_next = 0, sb_film = 0, sb_says_pro = 0;
  void *set = sb_set;
  memcpy(program + SB_WHOLE_VT + SB_SETTING_SET, &set, 8);
  memcpy(program + SB_DECIMAL_VT + SB_SETTING_SET, &set, 8);
  for (int i = 0; i < S_ALL; i++) {
    for (int k = 0; k < 2; k++) {
      sb_world *w = k ? &sb_without : &sb;
      w->s[i].flags = S_NOBODY;
      sb_put(w, i, sb_plain && i == S_TEXTURES ? -1 : sb_known[i].value, 0);
    }
    sb.s[i].table = program + (i < S_DECIMALS ? SB_DECIMAL_VT : SB_WHOLE_VT);
    void *p[2] = {&sb.s[i], sb.s[i].whole};
    memcpy(program + sb_known[i].at, p, 16);
  }
  sb_write_code();
  static const uint16_t name[] = u"SIE_MFSRUpscaler";
  memcpy(program + SB_PLUG_IN, name, sizeof name);
  sb_module[0] = program + SB_PLUG_IN_VT, sb_module[1] = program + SB_PLUG_IN_VT + 0x60;
  program[SB_MODULES_MADE] = program[SB_ASKED_PRO] = program[SB_MAIN_KNOWN] = 1;
  *sb_word(SB_MAIN_ID) = 77;
  sb_mode(mode);
}

/* As if QSSR had never been there? Also who set each last, or the game could not change it. */
static int sb_is_back(void) {
  int same = sb.s[S_PSSR].table == program + SB_WHOLE_VT;
  for (int i = 0; i < S_ALL; i++) {
    float d = sb_get(&sb, i) - sb_get(&sb_without, i);
    if (d < 1e-4f && d > -1e-4f && sb.s[i].flags == sb_without.s[i].flags)
      continue;
    same = 0;
    printf("     %s: %g by %x, without QSSR %g by %x\n", sb_known[i].name, sb_get(&sb, i),
           sb.s[i].flags >> 24, sb_get(&sb_without, i), sb_without.s[i].flags >> 24);
  }
  return same;
}

static const ff7r_scene sb_scenes[] = {
    {1920, 1080, .25f, -.25f, 1}, {1920, 1080, -.125f, .375f, 0}, {1920, 1080, .5f, .5f, 0},
    {1536, 864, -.5f, .1f, 1},    {1280, 720, 0, 0, 0},
};
static const float sb_exposures[] = {1, .5f, 2, 1, 12};
