/* A pretend Silent Hill 2: its settings, its PSSR plug-in and its pictures, as read from the
 * program, for both versions. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../games/silent_hill_2/agent.h"
#include "../../payload/game.h"
#undef qb
#undef me
#include "scenes.h"

typedef struct {
  void *table;
  uint64_t other[2];
  uint32_t flags, zero; /* at 0x18 */
  const char *name;
  float value;
} sh2_setting;

/* what the build headers say, for a version that is chosen while the test runs */
typedef struct {
  const qb_game *game;
  int is_newer;
  uint32_t reads, spare, start, asks_pro, asks_module;
  uint32_t pssr, pssr_vt, upscaler, upscaler_vt, extension, engine, engine_list;
  uint32_t settings, settings_vt, settings_find, setting_set, setting_int, setting_float;
  uint32_t thread_tag, slot_pssr;
} sh2_version;
#define SH2_THIS_VERSION                                                                           \
  .is_newer = SH2_PSSR_KIND == 1100, .reads = SH2_READS_PER_PICTURE, .spare = SH2_SPARE,           \
  .start = SH2_START, .asks_pro = SH2_ASKS_PRO, .asks_module = SH2_ASKS_MODULE, .pssr = SH2_PSSR,  \
  .pssr_vt = SH2_PSSR_VT, .upscaler = SH2_UPSCALER, .upscaler_vt = SH2_UPSCALER_VT,                \
  .extension = SH2_EXTENSION, .engine = SH2_ENGINE, .engine_list = SH2_ENGINE_LIST,                \
  .settings = SH2_SETTINGS, .settings_vt = SH2_SETTINGS_VT, .settings_find = SH2_SETTINGS_FIND,    \
  .setting_set = SH2_SETTING_SET, .setting_int = SH2_SETTING_INT,                                  \
  .setting_float = SH2_SETTING_FLOAT, .thread_tag = SH2_THREAD_TAG, .slot_pssr = SH2_SLOT_PSSR
extern const qb_game qb_game_silent_hill_2_01_006, qb_game_silent_hill_2_01_007;
#include "../../games/silent_hill_2/build_01.006.h"
static const sh2_version sh2_106 = {.game = &qb_game_silent_hill_2_01_006, SH2_THIS_VERSION};
_Static_assert(__builtin_offsetof(sh2_setting, flags) == SH2_SETTING_FLAGS, "layout");
#include "../../games/silent_hill_2/build_01.007.h" /* gives the same names new values */
static const sh2_version sh2_107 = {.game = &qb_game_silent_hill_2_01_007, SH2_THIS_VERSION};
_Static_assert(__builtin_offsetof(sh2_setting, flags) == SH2_SETTING_FLAGS, "layout");
static const sh2_version *sh2 = &sh2_106;

/* what the base console's Performance mode could look like, set with the game's own priorities */
static const sh2_setting sh2_at_start[] = {
    {.name = "r.DynamicRes.OperationMode", .value = 2, .flags = 0x05000020},
    {.name = "r.ScreenPercentage", .value = 72.5f, .flags = 0x02000020},
    {.name = "r.ViewTextureMipBias.Min", .value = -2, .flags = 0x00000020},
    {.name = "r.ViewTextureMipBias.Offset", .value = -.3f, .flags = 0x00000020},
    {.name = "r.DynamicRes.MaxScreenPercentage", .value = 74.2f, .flags = 0x05000020},
    {.name = "r.PSSR.Enabled", .value = 0, .flags = 0x0a000020},
    {.name = "r.PSSR.Quality", .value = 3, .flags = 0x0a000020},
};
enum { SH2_ALL = sizeof sh2_at_start / sizeof *sh2_at_start };
static sh2_setting sh2_settings[SH2_ALL];
static int sh2_is_stubborn, sh2_plug_in_on, sh2_wrong, sh2_context;

static void sh2_fail(const char *why) {
  if (!sh2_wrong++)
    printf("FAIL the pretend Silent Hill 2: %s\n", why);
}
static void sh2_set(sh2_setting *s, const uint16_t *text, uint32_t priority, uint64_t tag);
static void sh2_set_number(int i, float v, int clear_after) {
  char plain[32];
  uint16_t text[32];
  snprintf(plain, sizeof plain, "%g", v);
  for (int k = 0; k < 32; k++)
    text[k] = (uint8_t)plain[k];
  sh2_settings[i].flags &= 0xffff;
  sh2_set(&sh2_settings[i], text, sh2->is_newer ? 0x08000000 : 0x06000000, 0);
  if (clear_after)
    sh2_settings[i].flags &= 0xffff;
}
/* the plug-in hears of a change and changes four other settings; the newer one only three */
static void sh2_apply(void) {
  static const float half[] = {41.666f, 44, 50, 56, 61, 66.6f};
  int on = sh2_settings[SH2_ENABLED].value != 0;
  if (on == sh2_plug_in_on)
    return;
  sh2_plug_in_on = on;
  if (!sh2->is_newer)
    sh2_set_number(SH2_DYNAMIC_RESOLUTION, on ? 0 : 2, !on);
  sh2_set_number(SH2_SCREEN_PERCENTAGE, on ? half[(int)sh2_settings[SH2_QUALITY].value] : 100, !on);
  sh2_set_number(SH2_MIP_BIAS_LEAST, on ? -2.58496f : -2, !on);
  sh2_set_number(SH2_MIP_BIAS_MORE, on ? -1 : -.3f, !on);
}
static void sh2_set(sh2_setting *s, const uint16_t *text, uint32_t priority, uint64_t tag) {
  char plain[32] = "", *end;
  for (int k = 0; k < 31 && text[k]; k++)
    plain[k] = (char)text[k];
  float v = strtof(plain, &end);
  if (sh2->is_newer && tag)
    sh2_fail("a setting got a tag that is none");
  if (end == plain || *end)
    sh2_fail("a setting got something that is no number");
  if (priority < (s->flags & 0xff000000))
    return; /* like the engine: somebody more important set it */
  if (!(sh2_is_stubborn && s == &sh2_settings[SH2_DYNAMIC_RESOLUTION]))
    s->value = v;
  s->flags = (s->flags & 0xffffff) | priority;
  if (s == &sh2_settings[SH2_ENABLED] && program && *(void **)(program + sh2->pssr))
    sh2_apply();
}
static int sh2_whole(sh2_setting *s) {
  return (int)s->value;
}
static float sh2_number(sh2_setting *s) {
  return s->value;
}
static void *sh2_find(void *manager, const uint16_t *name, int one) {
  char plain[40] = "";
  for (int k = 0; k < 39 && name[k]; k++)
    plain[k] = (char)name[k];
  for (int i = 0; i < SH2_ALL; i++)
    if (one == 1 && manager && !strcmp(plain, sh2_settings[i].name))
      return &sh2_settings[i];
  sh2_fail("asked for a setting that does not exist");
  return 0;
}

static void *sh2_import(int i) {
  void *fn;
  memcpy(&fn, program + sh2->slot_pssr + 8 * i, 8);
  return fn;
}
/* The plug-in reserves what PSSR asks for; reserving nothing is an error, and the game stops. */
static void sh2_reserve(int ask) {
  uint64_t need[4] = {0}, settings[16] = {0};
  if (((int (*)(void *, void *))sh2_import(ask))(need, settings))
    sh2_fail("no answer about memory");
  if (!need[0] || !need[2] || need[0] & 0x3fff || !need[1] || need[1] & (need[1] - 1) || need[3])
    sh2_fail("this amount of memory would stop the game");
  void *object = 0;
  if (((int (*)(void **, void *))sh2_import(ask + 1))(&object, settings) || !object)
    sh2_fail("nothing was made");
}
static uint8_t sh2_object[0x30], sh2_upscaler[8];
static void sh2_started(int pro, int module) {
  if (pro != 1 || module < 0) {
    sh2_fail("the start-up was told no");
    return;
  }
  if (((int (*)(void))sh2_import(0))())
    sh2_fail("Init");
  sh2_reserve(1);
  void *vt = program + sh2->pssr_vt, *uvt = program + sh2->upscaler_vt, *p = sh2_object,
       *u = sh2_upscaler;
  memcpy(sh2_object, &vt, 8), sh2_object[9] = 1;
  memcpy(sh2_upscaler, &uvt, 8);
  memcpy(program + sh2->pssr, &p, 8), memcpy(program + sh2->upscaler, &u, 8);
  memcpy(program + sh2->extension, &u, 8);
}

static void sh2_open(void) {
  static void *manager[1];
  void *m = manager, *find = sh2_find, *set = sh2_set, *whole = sh2_whole, *number = sh2_number;
  uint32_t table = sh2->settings_vt + 0x1000;
  memcpy(sh2_settings, sh2_at_start, sizeof sh2_settings);
  sh2_plug_in_on = sh2_context = sh2_is_stubborn = 0;
  manager[0] = program + sh2->settings_vt;
  memcpy(program + sh2->settings, &m, 8);
  memcpy(program + sh2->settings_vt + sh2->settings_find, &find, 8);
  memcpy(program + table + sh2->setting_set, &set, 8);
  memcpy(program + table + sh2->setting_int, &whole, 8);
  memcpy(program + table + sh2->setting_float, &number, 8);
  for (int i = 0; i < SH2_ALL; i++)
    sh2_settings[i].table = program + table;
  static uint8_t engine[0x1000] __attribute__((aligned(8)));
  void *e = engine;
  memcpy(engine + sh2->engine_list, &m, 8);
  memcpy(program + sh2->engine, &e, 8);
  *(uint32_t *)(thread_pointer() - sh2->thread_tag) = 2;
}

static const ff7r_scene sh2_scenes[] = {
    {1920, 1080, .25f, -.25f, 1}, {1920, 1080, -.125f, .375f, 0}, {1920, 1080, .5f, .5f, 0},
    {1536, 864, -.5f, .1f, 1},    {1920, 1080, 0, 0, 0},
};
/* the same block as FF7 Rebirth's, with the numbers this plug-in puts in */
static uint8_t *sh2_block(const ff7r_scene *s) {
  uint8_t *b = ff7r_block(s);
  const float near_far[] = {10, 100000}, motion[] = {-.5f * (float)s->w, .5f * (float)s->h, 0, 0};
  const float exposure[] = {1, 300};
  memcpy(b + 0xe8, near_far, 8);
  memcpy(b + 0x100, motion, 16);
  memcpy(b + 0x64, exposure, 8);
  if (sh2->is_newer) { /* eight more bytes behind the drawn size */
    memmove(b + 0x100, b + 0xf8, 0x40);
    memset(b + 0xf8, 0, 8);
  }
  return b;
}
/* what the game's own options do while QSSR is on */
enum {
  SH2_NOTHING,
  SH2_PSSR_OFF,
  SH2_OTHER_MODE,
  SH2_LOCKED_MODE,
  SH2_PSSR_ON,
  SH2_OFF_AND_MODE,
  SH2_ON_AND_MODE,
};
static void sh2_do(int what) {
  if (what == SH2_PSSR_OFF)
    sh2_set(&sh2_settings[SH2_ENABLED], u"0", 0x0a000000, 0);
  if (what == SH2_OFF_AND_MODE || what == SH2_ON_AND_MODE) {
    sh2_set(&sh2_settings[SH2_ENABLED], what == SH2_ON_AND_MODE ? u"1" : u"0", 0x0a000000, 0);
    sh2_set(&sh2_settings[SH2_SCREEN_PERCENTAGE], what == SH2_ON_AND_MODE ? u"77" : u"88",
            0x0a000000, 0);
  }
  if (what == SH2_PSSR_ON)
    sh2_set(&sh2_settings[SH2_ENABLED], u"1", 0x0a000000, 0);
  if (what == SH2_OTHER_MODE || what == SH2_LOCKED_MODE) {
    sh2_set(&sh2_settings[SH2_DYNAMIC_RESOLUTION], u"1", 0x0a000000, 0);
    sh2_set(&sh2_settings[SH2_SCREEN_PERCENTAGE], u"77", 0x0a000000, 0);
    sh2_is_stubborn = what == SH2_LOCKED_MODE;
  }
}
/* The game's main thread sets its next picture up from the settings, after the controller read. */
static void sh2_look_at_settings(void) {
  if (!sh2_plug_in_on || sh2_is_stubborn)
    return;
  if (sh2_settings[SH2_MIP_BIAS_LEAST].value != -2 || sh2_settings[SH2_MIP_BIAS_MORE].value != -.3f)
    sh2_fail("textures are not as sharp as without QSSR");
  if (sh2_settings[SH2_DYNAMIC_RESOLUTION].value && sh2_settings[SH2_LARGEST].value > 50)
    sh2_fail("it draws more than QSSR was meant to get");
}
/* One picture; 1 = by PSSR. 0 = the game's own upscaler. */
static int sh2_picture(int too_large) {
  uint32_t words = 0;
  if (!sh2_plug_in_on)
    return 0;
  if (!sh2_context)
    sh2_reserve(4), sh2_context = 1;
  if (((int (*)(void *, uint32_t *))sh2_import(7))(0, &words) || !words)
    return 0;
  struct {
    void *at;
    uint32_t words, zero;
  } packet = {commands, words, 0};
  /* it varies its size, if that is on */
  static int n;
  int varies = sh2_settings[SH2_DYNAMIC_RESOLUTION].value != 0;
  uint8_t *block = sh2_block(&sh2_scenes[varies && n++ & 1 ? 3 : 1]);
  if (too_large)
    *(uint32_t *)(block + 0xf0) = 2560;
  ((int (*)(void *, void *, void *))sh2_import(8))(0, &packet, block);
  return 1;
}
