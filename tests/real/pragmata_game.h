/* A pretend Pragmata: its graphics device, its engine's upscalers, the game's own code that asks
 * for one, and its pictures, as read from the program. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../games/pragmata/agent.h"
#include "../../games/pragmata/build_01.200.000.h"
#include "../../payload/game.h"
#undef qb
#undef me
#include "scenes.h"

extern const qb_game qb_game_pragmata;

/* This pretend game takes its places from the same file as our code, so a slip there would not
 * show. Hence the numbers as read from the program, once more. */
_Static_assert(PG_USED_KIND == 0 && PG_USED_SCALE == 0x10 && PG_USED_MAY == 0x28 &&
                   PG_USED_OBJECT == 0x38 && PG_USED_CHANGE == 0x50 && PG_ASKED_KIND == 8 &&
                   PG_ASKED_ON == 0xc && PG_ASKER == 0xb8 && PG_ASKER_WANTS == 0x48 &&
                   PG_ASKER_STEP == 0x50 && PG_KIND_FSR1 == 3 && PG_KIND_PSSR == 10,
               "the engine's upscalers");
_Static_assert(PG_RENDERER == 0xc88b4b8 && PG_RENDERER_DEVICE == 0x20 && PG_DEVICE_OUTPUT == 8 &&
                   PG_DEVICE_IS_4K == 0x10 && PG_DEVICE_HAS_PSSR == 0x845 &&
                   PG_DEVICE_CONTEXT == 0x868 && PG_POOL == 0xcaa1e08 &&
                   PG_SHARED_POOL == 0xc97ccc8 && PG_UPSCALING == 0xc88ecd8 &&
                   PG_GRAPHICS == 0xc88c678,
               "the graphics device, and where all of it starts");
_Static_assert(PG_PSSR_TAKES_AT == 0xa1c3788 && PG_PSSR_TAKES == 0x8bde690 &&
                   PG_FSR1_TAKES_AT == 0xa1c2818 && PG_FSR1_TAKES == 0x8bc7720,
               "where the quality is taken over");

enum { PG_PERFORMANCE = 4, PG_BALANCED = 3 }; /* FSR 1's qualities: 1920x1080 and a larger one */
static uint8_t *pg_renderer[8], *pg_holder[2], *pg_upscaling[2], *pg_context[2], *pg_graphics[0x20];
static uint8_t pg_device[0x900] __attribute__((aligned(16)));
static uint8_t pg_asked[0x20] __attribute__((aligned(16)));
static uint8_t pg_used[0x80] __attribute__((aligned(16)));
static uint8_t pg_asker[0x60] __attribute__((aligned(16)));
static uint8_t pg_object[2][0x100];
static int pg_its_own;  /* FSR 1 came back without us: it draws in 3840x2160 for a moment */
static int pg_between;  /* scenes: so many pictures without an upscaler */
static int pg_was_ours; /* QSSR's upscaler was asked for since FSR 1 last came */
static int pg_wrong, pg_option, pg_film, pg_no_shaders, pg_starts;
static volatile long pg_by_fsr1, pg_by_pssr, pg_by_nobody;

#define PG_WORD(object, at) (*(volatile uint32_t *)((object) + (at)))

static void pg_fail(const char *why) {
  if (!pg_wrong++)
    printf("FAIL the pretend Pragmata: %s\n", why);
}
static void *pg_import(int i) {
  void *fn;
  memcpy(&fn, program + PG_SLOT_PSSR + 8 * i, 8);
  return fn;
}

/* ---- the program ---- */

static void pg_reserve(int ask, uint32_t at) {
  uint64_t need[4] = {0}, settings[16] = {0};
  void *object = 0;
  if (((int (*)(void *, void *))pg_import(ask))(need, settings) || !need[0] || !need[2] ||
      need[1] & (need[1] - 1) || need[3])
    pg_fail("this answer about memory would stop the start-up");
  if (((int (*)(void **, void *))pg_import(ask + 1))(&object, settings) || !object)
    pg_fail("nothing was made");
  memcpy(pg_device + at, &object, 8);
}
/* each upscaler takes the quality over: its table leads here, or to us first */
static void pg_pssr_takes(uint8_t *object) {
  PG_WORD(object, 0x84) = PG_WORD(pg_used, PG_USED_SCALE);
}
static void pg_fsr1_takes(uint8_t *object) {
  PG_WORD(object, 0xc) = PG_WORD(pg_used, PG_USED_SCALE);
}
static int pg_started(uint8_t *device) {
  if (device != pg_device || pg_starts++)
    pg_fail("the start-up ran twice, or with another device");
  if (((int (*)(void))pg_import(0))())
    pg_fail("Init");
  pg_reserve(1, 0x848);
  pg_reserve(4, PG_DEVICE_CONTEXT);
  return 1; /* its caller says that the device has PSSR now */
}
static void pg_bytes(uint32_t at, const char *bytes, int n) {
  memcpy(program + at, bytes, (size_t)n);
}
/* The real first bytes everywhere, which the payload compares; then our own code */
static void pg_write_code(void) {
  const qb_game *g = &qb_game_pragmata;
  for (int i = 0; i < g->nchecks; i++)
    memcpy(program + g->checks[i].off, g->checks[i].bytes, 8);
  void *takes[] = {pg_pssr_takes, pg_fsr1_takes};
  static const uint32_t at[] = {PG_PSSR_TAKES, PG_FSR1_TAKES};
  static const uint32_t in_table[] = {PG_PSSR_TAKES_AT, PG_FSR1_TAKES_AT};
  for (int i = 0; i < 2; i++) { /* mov rax, there; jmp rax */
    uint8_t *code = program + at[i];
    pg_bytes(at[i], "\x48\xb8", 2), memcpy(code + 2, &takes[i], 8);
    pg_bytes(at[i] + 10, "\xff\xe0", 2);
    memcpy(program + in_table[i], &code, 8);
  }
  /* the start-up: keep the argument, load the library, and on an error answer 0 */
  pg_bytes(PG_START + 8, "\x53\x48\x83\xec\x08\x48\x89\xfb\xbf\x37\x01\0\0\xeb", 14);
  program[PG_START + 22] = PG_ASKS_MODULE - 5 - (PG_START + 23);
  int32_t to = (int32_t)(PG_SLOT_LOAD_MODULE - (0x8fc17c0 + 6)); /* where its call goes */
  pg_bytes(0x8fc17c0, "\xff\x25", 2), memcpy(program + 0x8fc17c2, &to, 4);
  void *fn = pg_started;
  pg_bytes(PG_ASKS_MODULE + 3, "\x11\x48\x89\xdf\x48\xb8", 6);
  memcpy(program + PG_ASKS_MODULE + 9, &fn, 8);
  pg_bytes(PG_ASKS_MODULE + 17, "\xff\xd0\xeb\x02\x31\xc0", 6);
  pg_bytes(PG_ASKS_MODULE + 23, "\x48\x83\xc4\x08\x5b\x41\x5e\x41\x5f\x5d\xc3", 11);
  /* where it hands on how much memory there is: a frame before, and after it both answers */
  pg_bytes(PG_BUDGET_AT - 15, "\x55\x48\x89\xe5\x48\x81\xec\0\1\0\0\x48\x89\x7d\x88", 15);
  memcpy(program + PG_BUDGET_AT, (uint8_t[])PG_BUDGET_STOCK, 18);
  pg_bytes(PG_BUDGET_AT + 18, "\x48\x8b\x06\x48\x89\xfa\xc9\xc3", 8);
}
static int pg_has_stock_code(void) {
  return !memcmp(program + PG_BUDGET_AT, (uint8_t[])PG_BUDGET_STOCK, 18);
}

/* Runs those eighteen bytes as they are now. What the game leaves free, of `there_is` bytes: */
static uint64_t pg_leaves(uint64_t there_is) {
  typedef struct {
    uint64_t budget, pool;
  } answers;
  uint64_t mark = 0x1234567890;
  memcpy(program + 0xcac1e38, &mark, 8);
  answers a = ((answers (*)(uint64_t))(program + PG_BUDGET_AT - 15))(there_is & ~0x3fffffull);
  if (a.pool != mark)
    pg_fail("the pool's object got lost");
  return there_is - a.budget;
}
/* also where the size's bytes borrow from each other */
static int pg_budget_is(uint64_t less) {
  static const uint64_t sizes[] = {0x180000000, 0x101000000, 0x200000000, 0x2ffc00000, 0x104000000};
  int good = 1;
  for (int i = 0; i < 5; i++)
    good &= pg_leaves(sizes[i]) == less;
  return good;
}

static void pg_open(void) {
  memset(pg_device, 0, sizeof pg_device), memset(pg_asked, 0, sizeof pg_asked);
  memset(pg_used, 0, sizeof pg_used), memset(pg_asker, 0, sizeof pg_asker);
  pg_film = pg_no_shaders = pg_starts = pg_its_own = pg_was_ours = pg_between = 0;
  pg_option = PG_PERFORMANCE;
  uint8_t *roots[] = {(uint8_t *)pg_renderer, (uint8_t *)pg_upscaling, (uint8_t *)pg_graphics};
  memcpy(program + PG_UPSCALING, &roots[1], 8);
  memcpy(program + PG_GRAPHICS, &roots[2], 8);
  pg_holder[1] = pg_device;
  pg_renderer[PG_RENDERER_DEVICE / 8] = (uint8_t *)pg_holder;
  pg_upscaling[1] = pg_asked;
  pg_context[1] = pg_used;
  pg_graphics[PG_ASKER / 8] = pg_asker;
  void *p = pg_context;
  memcpy(pg_asked, &p, 8);
  pg_device[PG_DEVICE_IS_4K] = 1;
  PG_WORD(pg_asker, PG_ASKER_WANTS) = PG_WORD(pg_asker, 0x4c) = PG_KIND_FSR1;
  PG_WORD(pg_asked, PG_ASKED_KIND) = PG_WORD(pg_used, PG_USED_KIND) = PG_KIND_FSR1;
  PG_WORD(pg_used, PG_USED_SCALE) = pg_option;
  pg_asked[PG_ASKED_ON] = pg_used[8] = 1;
  pg_used[PG_USED_MAY + PG_KIND_FSR1] = 1;
  p = pg_object[0], memcpy(pg_used + PG_USED_OBJECT, &p, 8);
  pg_write_code();
}
/* The game makes its graphics: from now on the memory is taken. What stays free: */
static uint64_t pg_make_graphics(void) {
  uint64_t left = pg_leaves(0x180000000 + 0x300000);
  uint8_t *renderer = (uint8_t *)pg_renderer;
  uint64_t pool = 0x4000000000;
  memcpy(program + PG_RENDERER, &renderer, 8);
  memcpy(program + PG_POOL, &pool, 8);
  return left;
}

/* ---- a picture ---- */

/* the game's own code that asks (0x70a7390) */
static void pg_ask(void) {
  if (pg_between) { /* it does not look; the next scene asks */
    if (!--pg_between && !PG_WORD(pg_asker, PG_ASKER_STEP))
      PG_WORD(pg_asker, PG_ASKER_STEP) = 1;
    return;
  }
  uint32_t wants = PG_WORD(pg_asker, PG_ASKER_WANTS);
  int ready = PG_WORD(pg_used, PG_USED_KIND) == PG_WORD(pg_asked, PG_ASKED_KIND) &&
              !PG_WORD(pg_used, PG_USED_CHANGE);
  switch (PG_WORD(pg_asker, PG_ASKER_STEP)) {
  case 0:
    if (PG_WORD(pg_asker, 0x4c) != wants)
      PG_WORD(pg_asker, PG_ASKER_STEP) = 1;
    else if (PG_WORD(pg_used, PG_USED_SCALE) != (uint32_t)pg_option)
      PG_WORD(pg_asker, PG_ASKER_STEP) = 2;
    PG_WORD(pg_asker, 0x4c) = PG_WORD(pg_asked, PG_ASKED_KIND);
    break;
  case 1:
    PG_WORD(pg_asked, PG_ASKED_KIND) = wants;
    PG_WORD(pg_asker, PG_ASKER_STEP) = 2;
    break;
  case 2:
    if (PG_WORD(pg_asked, PG_ASKED_KIND) != wants) {
      PG_WORD(pg_asker, PG_ASKER_STEP) = 1;
    } else if (ready) {
      PG_WORD(pg_used, PG_USED_SCALE) = (uint32_t)pg_option;
      pg_asked[PG_ASKED_ON] = 1;
      PG_WORD(pg_asker, PG_ASKER_STEP) = 0;
    }
  }
}
/* the engine, before each picture (0x21b140) */
static void pg_change(void) {
  uint32_t kind = PG_WORD(pg_asked, PG_ASKED_KIND);
  if (kind > 14 || !pg_used[PG_USED_MAY + kind])
    kind = 0;
  pg_used[8] = pg_asked[PG_ASKED_ON];
  void *p = kind ? pg_object[kind == PG_KIND_PSSR] : 0;
  int is_new = kind != PG_WORD(pg_used, PG_USED_KIND);
  if (is_new) {
    if (kind == PG_KIND_PSSR && !pg_device[PG_DEVICE_HAS_PSSR])
      pg_fail("PSSR without its start-up");
    PG_WORD(pg_used, PG_USED_SCALE) = 0;
    PG_WORD(pg_used, PG_USED_KIND) = kind;
    memcpy(pg_used + PG_USED_OBJECT, &p, 8);
  }
  if (p) {
    void (*takes)(void *);
    memcpy(&takes, program + (kind == PG_KIND_PSSR ? PG_PSSR_TAKES_AT : PG_FSR1_TAKES_AT), 8);
    takes(p);
  }
  pg_was_ours |= kind == PG_KIND_PSSR;
  if (is_new && kind == PG_KIND_FSR1) {
    /* after us 1920x1080, once; else as without us */
    if (PG_WORD(pg_object[0], 0xc) != (pg_was_ours ? PG_PERFORMANCE : 0))
      pg_fail("FSR 1 came back with another quality than it should");
    pg_its_own = !pg_was_ours;
    pg_was_ours = 0;
  }
}

/* the "1100" block with what this engine puts in */
static uint8_t *pg_block(const ff7r_scene *s) {
  uint8_t *b = ff7r_block(s);
  const float near_far[] = {.1f, 5000}, motion[] = {1, 1, 0, 0}, exposure[] = {1, 300};
  memcpy(b + 0xe8, near_far, 8);
  memcpy(b + 0x100, motion, 16);
  memcpy(b + 0x64, exposure, 8);
  memmove(b + 0x100, b + 0xf8, 0x40);
  memset(b + 0xf8, 0, 8);
  return b;
}
static void pg_pssr(int too_large) {
  static const float scales[] = {1, .8333f, .6667f, .6f, .5f, .4f, .3333f};
  uint32_t words = 0, quality = PG_WORD(pg_object[1], 0x84);
  float scale = quality < 7 ? scales[quality] : 1;
  ff7r_scene s = {(uint32_t)(3840 * scale + .5f), (uint32_t)(2160 * scale + .5f), .25f, -.25f, 0};
  if (s.w > 1920 || s.h > 1080)
    pg_fail("it draws more than QSSR takes");
  if (too_large)
    s.w = 2560, s.h = 1440;
  if (pg_no_shaders || ((int (*)(void *, uint32_t *))pg_import(7))(0, &words)) {
    pg_by_nobody++;
    return;
  }
  struct {
    void *at;
    uint32_t words, zero;
  } packet = {commands, words, 0};
  /* on an error the real one sends nothing and goes on */
  if (((int (*)(void *, void *, void *))pg_import(8))(0, &packet, pg_block(&s)))
    pg_by_nobody++;
  else
    pg_by_pssr++;
}
/* One picture; 1 = by the game's own upscaler */
static int pg_picture(int too_large) {
  pg_ask();
  pg_change();
  if (pg_film)
    return 0;
  uint32_t kind = pg_used[8] ? PG_WORD(pg_used, PG_USED_KIND) : 0;
  if (kind == PG_KIND_PSSR)
    pg_pssr(too_large);
  uint32_t quality = PG_WORD(pg_object[0], 0xc);
  if (kind == PG_KIND_FSR1 && (quality > PG_PERFORMANCE || (!quality && !pg_its_own)))
    pg_fail("FSR 1 drew at a quality that is not the game's");
  if (quality)
    pg_its_own = 0;
  pg_by_fsr1 += kind == PG_KIND_FSR1;
  return kind == PG_KIND_FSR1;
}

/* ---- what the player and the game do ---- */

enum {
  PG_NOTHING,
  PG_OTHER_QUALITY, /* the game's option for FSR 1 */
  PG_ASKS_AGAIN,    /* the game wants its upscaler anew */
  PG_NO_UPSCALER,   /* asks for none, as at the end of a scene */
  PG_NOT_4K,
  PG_IN_4K,
  PG_FILM,
  PG_FILM_END,
};
static void pg_do(int what) {
  if (what == PG_OTHER_QUALITY)
    pg_option ^= PG_PERFORMANCE ^ PG_BALANCED;
  if (what == PG_ASKS_AGAIN)
    PG_WORD(pg_asker, PG_ASKER_STEP) = 1;
  if (what == PG_NO_UPSCALER) {
    PG_WORD(pg_asked, PG_ASKED_KIND) = 0;
    pg_between = 60;
  }
  if (what == PG_NOT_4K || what == PG_IN_4K)
    pg_device[PG_DEVICE_IS_4K] = what == PG_IN_4K;
  if (what == PG_FILM || what == PG_FILM_END)
    pg_film = what == PG_FILM;
}
/* as in a game without QSSR? */
static int pg_is_back(void) {
  return PG_WORD(pg_asked, PG_ASKED_KIND) == PG_KIND_FSR1 && pg_asked[PG_ASKED_ON] == 1 &&
         PG_WORD(pg_used, PG_USED_KIND) == PG_KIND_FSR1 &&
         PG_WORD(pg_used, PG_USED_SCALE) == (uint32_t)pg_option &&
         PG_WORD(pg_asker, PG_ASKER_WANTS) == PG_KIND_FSR1 && !PG_WORD(pg_asker, PG_ASKER_STEP);
}

static const ff7r_scene pg_scenes[] = {
    {1536, 864, .25f, -.25f, 1}, {1536, 864, -.125f, .375f, 0}, {1920, 1080, .5f, .5f, 0},
    {1280, 720, -.5f, .1f, 1},   {1420, 799, 0, 0, 0},
};
