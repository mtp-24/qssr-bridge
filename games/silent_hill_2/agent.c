/* Silent Hill 2 inside the game. Its Unreal Engine has a plug-in that calls Sony's PSSR 1:
 * agent/pssr1.c answers. Here is how that plug-in is started and switched.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "agent.h"
#include "../../agent/unreal.h"
#include QB_BUILD_HEADER

const qssr_size qb_size = QSSR_2160P_FROM_1080P; /* quality 2 draws at most that */
const pssr1_facts pssr1_game = {
    .asks_pro = SH2_ASKS_PRO,
    .asks_module = SH2_ASKS_MODULE,
    .thread_tag = SH2_THREAD_TAG,
    .second = SH2_READS_PER_SECOND,
    .reads_per_picture = SH2_READS_PER_PICTURE,
    .memory = 0x10000, /* it stops with an error when it can't reserve what it is told */
};

#define me              (*(sh2_state *)qb_slot)
#define GAME(type, off) (*(type volatile *)(qb.game + (off)))
#define QUALITY         2 /* 1920x1080: 5, 2557x1439, costs too much time */
#define LARGEST         50 /* percent: the same 1920x1080, when the game varies its size */

static const uint16_t names[SH2_SETTINGS_USED][33] = {
    [SH2_DYNAMIC_RESOLUTION] = u"r.DynamicRes.OperationMode",
    [SH2_SCREEN_PERCENTAGE] = u"r.ScreenPercentage",
    [SH2_MIP_BIAS_LEAST] = u"r.ViewTextureMipBias.Min",
    [SH2_MIP_BIAS_MORE] = u"r.ViewTextureMipBias.Offset",
    [SH2_LARGEST] = u"r.DynamicRes.MaxScreenPercentage",
    [SH2_ENABLED] = u"r.PSSR.Enabled",
    [SH2_QUALITY] = u"r.PSSR.Quality",
};

/* ---- the engine's settings ---- */

static void *method(void *object, uint32_t off) {
  return *(void **)(*(uint8_t **)object + off);
}

static int find_settings(void) {
  void *manager = GAME(void *, SH2_SETTINGS);
  if (!manager || *(uint8_t **)manager != qb.game + SH2_SETTINGS_VT)
    return 0;
  void *(*find)(void *, const uint16_t *, int) = method(manager, SH2_SETTINGS_FIND);
  for (int i = 0; i < SH2_SETTINGS_USED; i++)
    if (!me.settings[i] && !(me.settings[i] = find(manager, names[i], 1)))
      return 0;
  return 1;
}

static int whole(int i) {
  return ((int (*)(void *))method(me.settings[i], SH2_SETTING_INT))(me.settings[i]);
}
static float number(int i) {
  return ((float (*)(void *))method(me.settings[i], SH2_SETTING_FLOAT))(me.settings[i]);
}
static volatile uint32_t *flags(int i) {
  return (volatile uint32_t *)((uint8_t *)me.settings[i] + SH2_SETTING_FLAGS);
}

static void put(int i, float v, uint32_t old_flags) {
  unreal_put(me.settings[i], SH2_SETTING_SET, SH2_SETTING_FLAGS, SH2_PRIORITY, v, old_flags);
}

/* ---- for agent/pssr1.c ---- */

static void keep(void) {
  for (int i = 0; i < SH2_KEPT; i++) {
    me.kept[i] = number(i);
    me.kept_flags[i] = *flags(i);
  }
}
/* Asked at every controller read, so what is kept is never older than that. */
int pssr1_game_setting(void) {
  if (whole(SH2_ENABLED))
    return PSSR1_ON;
  if (!me.keeping)
    keep();
  return PSSR1_OFF;
}
static void put_back(void) {
  for (int i = 0; me.keeping && i < SH2_KEPT; i++)
    put(i, me.kept[i], me.kept_flags[i]);
  me.keeping = 0;
}
static void note_ours(void) {
  for (int i = 0; i < SH2_KEPT; i++) {
    me.ours[i] = number(i);
    me.our_flags[i] = *flags(i);
  }
}
static int is_ours(int i) {
  float d = number(i) - me.ours[i];
  return d < 1e-4f && d > -1e-4f;
}

/* Where we want something else than the plug-in:
 * - 01.006 stops the game from varying its drawing size, though QSSR can take that. So the game
 *   gets it back, but never draws more than at the plug-in's own size.
 * - It makes textures as sharp as for a 4K picture. QSSR collects detail at a smaller size, where
 *   that may make leaves shimmer. So they stay as the game has them without PSSR. */
static void correct_plug_in(void) {
  for (int i = SH2_MIP_BIAS_LEAST; i <= SH2_MIP_BIAS_MORE; i++) {
    put(i, me.kept[i], *flags(i));
    me.ours[i] = number(i);
  }
  if (!whole(SH2_DYNAMIC_RESOLUTION) && me.kept[SH2_DYNAMIC_RESOLUTION] != 0)
    put(SH2_DYNAMIC_RESOLUTION, me.kept[SH2_DYNAMIC_RESOLUTION], *flags(SH2_DYNAMIC_RESOLUTION));
  if (number(SH2_LARGEST) > LARGEST)
    put(SH2_LARGEST, LARGEST, *flags(SH2_LARGEST));
  me.ours[SH2_DYNAMIC_RESOLUTION] = number(SH2_DYNAMIC_RESOLUTION);
  me.ours[SH2_LARGEST] = number(SH2_LARGEST);
}

/* Only the largest drawing size changes before the plug-in goes on. */
static int cap_is_ours(void) {
  return is_ours(SH2_LARGEST) && !((*flags(SH2_LARGEST) ^ me.our_flags[SH2_LARGEST]) & 0xff000000);
}
int pssr1_game_prepare(void) {
  if (me.preparing && cap_is_ours())
    return 0;
  keep(); /* also when the game has set its own again */
  me.keeping = me.preparing = 1;
  int larger = number(SH2_LARGEST) > LARGEST;
  if (larger)
    put(SH2_LARGEST, LARGEST, *flags(SH2_LARGEST));
  me.ours[SH2_LARGEST] = number(SH2_LARGEST);
  me.our_flags[SH2_LARGEST] = *flags(SH2_LARGEST);
  return larger;
}
/* The player may have picked another mode meanwhile: that is what to put back later. */
static void prepared(void) {
  float largest = me.kept[SH2_LARGEST];
  uint32_t by = me.kept_flags[SH2_LARGEST];
  int ours = cap_is_ours();
  keep();
  if (ours)
    me.kept[SH2_LARGEST] = largest, me.kept_flags[SH2_LARGEST] = by;
  me.preparing = 0;
}

void pssr1_game_went_off(void) {
  if (me.preparing) { /* it never went on */
    if (cap_is_ours())
      put(SH2_LARGEST, me.kept[SH2_LARGEST], me.kept_flags[SH2_LARGEST]);
    me.keeping = me.preparing = 0;
    return;
  }
  /* chosen in the same moment as PSSR off: the newer choice counts */
  for (int i = 0; me.keeping && i < SH2_KEPT; i++) {
    uint32_t by = *flags(i) & 0xff000000;
    if (by && (!is_ours(i) || by != (me.our_flags[i] & 0xff000000)))
      me.kept[i] = number(i), me.kept_flags[i] = *flags(i);
  }
  put_back();
}

/* Another graphics mode was chosen, say: what the game wants now is for later, when QSSR is off. */
int pssr1_game_hold(void) {
  int bad = 0;
  if (!me.keeping || me.preparing) {
    /* the game switched it on itself: what it had before is the last we saw */
    me.keeping = 1;
    me.preparing = 0;
    correct_plug_in();
    if (!me.our_flags[SH2_SCREEN_PERCENTAGE]) /* else one may be the player's already */
      note_ours();
    for (int i = 0; i < SH2_KEPT; i++)
      if (is_ours(i)) /* set by the plug-in just now, not by the player */
        me.our_flags[i] = *flags(i);
  }
  for (int i = 0; i < SH2_KEPT; i++) {
    uint32_t now = *flags(i);
    if (is_ours(i) && !((now ^ me.our_flags[i]) & 0xff000000))
      continue;
    me.kept[i] = number(i);
    me.kept_flags[i] = now;
    put(i, me.ours[i], now);
    me.our_flags[i] = *flags(i);
    if (!is_ours(i))
      bad = -1; /* the others still, or the player's choice would be lost */
  }
  return bad;
}

int pssr1_game_set(int on) {
  if (on) {
    if (whole(SH2_QUALITY) != QUALITY)
      put(SH2_QUALITY, QUALITY, *flags(SH2_QUALITY));
    if (me.preparing)
      prepared();
    else if (!me.keeping)
      keep();
    me.keeping = 1;
  }
  put(SH2_ENABLED, (float)(on != 0), *flags(SH2_ENABLED));
  if (on) {
    correct_plug_in();
    note_ours();
  } else {
    put_back();
  }
  return (whole(SH2_ENABLED) != 0) == (on != 0) ? 0 : -1;
}

int pssr1_game_is_ready(void) {
  uint8_t *engine = GAME(uint8_t *, SH2_ENGINE);
  return engine && *(void **)(engine + SH2_ENGINE_LIST) && find_settings() && !whole(SH2_ENABLED) &&
         !GAME(void *, SH2_PSSR) && !GAME(void *, SH2_UPSCALER) && !GAME(void *, SH2_EXTENSION);
}

void pssr1_game_start(void) {
  keep(); /* the game may switch it on before we look again */
  ((void (*)(void *))(qb.game + SH2_START))(0); /* it does not look at its argument */
}

int pssr1_game_is_up(void) {
  uint8_t *pssr = GAME(uint8_t *, SH2_PSSR), *upscaler = GAME(uint8_t *, SH2_UPSCALER);
  return pssr && *(uint8_t **)pssr == qb.game + SH2_PSSR_VT && pssr[9] == 1 && upscaler &&
         *(uint8_t **)upscaler == qb.game + SH2_UPSCALER_VT && GAME(void *, SH2_EXTENSION);
}
