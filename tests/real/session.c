/* The whole payload against a pretend game with the real QSSR library in it, on a Mac.
 * usage: session <libraries> <gta6|ff7r|sh2|sh2-107|stellar|
 * pragmata> <scenario> [n|other-library|original]
 *        session <libraries> <game>[:<scenario>],<game>[:<scenario>],... chain
 * Each scenario is one process. A chain is several games, one after the other, without sending the
 * payload again; those with a scenario are refused by it.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "sh2_game.h"
#include "stellar_game.h"
#include "pragmata_game.h"
#include "../../payload/agc.h"
#include "../../payload/firmware.h"
#include "../../payload/new_version.h"
#include "../../payload/game.h"
#include "../../payload/log.h"
#include "../../payload/marker.h"
#include "../../payload/menu.h"
#include "../../payload/mount.h"
#include "../../payload/process.h"
#include "../../payload/session.h"
#include "../../payload/store.h"
#include "../../payload/thread.h"
#include "../../games/ff7_rebirth/agent.h"
#include "../../games/gta6/agent.h"
#undef qb
#include <pthread.h>
#include <setjmp.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>

enum { FASTER = 40, L3_LEFT = 0x82 };

extern const qb_game qb_game_ff7_rebirth, qb_game_gta6;
static const qb_game *g;
static const char *libraries, *scenario;
static int is_gta, is_sh2, is_sb, is_pg, is_original, number;
static console con;
static jmp_buf out;
static int left_with, bad;
static char last_told[256], all_told[8192];

static int is(const char *name) {
  return !strcmp(scenario, name);
}
static void check(int good, const char *what) {
  printf("%s %s %s %s: %s\n", good ? "ok  " : "FAIL", g->name, g->version, scenario, what);
  bad |= !good;
}
static void choose(const char *name) {
  is_gta = !strcmp(name, "gta6");
  is_sh2 = !strncmp(name, "sh2", 3);
  is_sb = !strcmp(name, "stellar");
  is_pg = !strcmp(name, "pragmata");
  sh2 = strcmp(name, "sh2-107") ? &sh2_106 : &sh2_107;
  g = is_gta   ? &qb_game_gta6
      : is_sh2 ? sh2->game
      : is_sb  ? &qb_game_stellar_blade
      : is_pg  ? &qb_game_pragmata
               : &qb_game_ff7_rebirth;
}

/* ---- the pretend game ---- */

static volatile int running, crashed, opened, loaded, buttons, game_does;
static volatile uint32_t pad_seen; /* the buttons the game got */
static volatile long game_frames, game_reads, own_pictures;
static pthread_mutex_t one_thread = PTHREAD_MUTEX_INITIALIZER;

static int real_pad(int handle, void *data) {
  (void)handle;
  *(uint32_t *)data = (uint32_t)buttons;
  return 0;
}
static int not_pro(void) {
  return 0;
}
static int no_module(uint32_t id) {
  (void)id;
  return -1;
}

static uint64_t usual_free_memory;
static void pragmata_starts(void) {
  usleep(60000); /* it takes a moment until the game makes its graphics */
  uint64_t left = pg_make_graphics();
  if (!is("no-memory"))
    console_free_memory = left;
}

static const qb_state *state(void);
static void *controller_loop(void *none) {
  (void)none;
  sb_is_main = 1;
  if (is_pg)
    pragmata_starts();
  while (running) {
    int (*pad)(int, void *);
    uint8_t data[0x100] = {0};
    memcpy(&pad, program + g->hooks[g->nhooks - 1].off, 8);
    /* what our side can only see at a read comes before a picture's four, the rest after them */
    if (is_sb && sb_break_in_leaving && game_reads % 4 == 0 &&
        ((const sb_state *)state())->phase == SB_TO_GAME)
      sb_do(SB_BREAK_IN), sb_break_in_leaving = 0;
    int does = game_does; /* once: another thread sets it */
    int early = is_sb && (does == SB_BREAK_IN || does == SB_LOCK);
    if (does && (!is_sb || (early && game_reads % 4 == 0)))
      is_sb ? sb_do(does) : is_pg ? pg_do(does) : sh2_do(does), game_does = 0;
    if (!is("no-controller") || pad == real_pad)
      pad(1, data), pad_seen = *(uint32_t *)data;
    if (is_sh2)
      sh2_look_at_settings();
    if (is_sb && game_reads % 4 == 3) {
      if (does && !early)
        sb_do(does), game_does = 0;
      sb_tick();
    }
    game_reads++;
    usleep(is_gta ? 300 : is_sh2 ? 400 / sh2->reads : 100); /* a picture takes 400 */
  }
  return 0;
}

static volatile int spoil, layer = 1; /* frames QSSR must refuse; GTA 6's extra layer */
static volatile long not_one_upscaler, odd_layers;
static uint32_t gta_w = 1920, gta_h = 1080, gta_out_w = 3840, gta_out_h = 2160;
static void gta_picture(void) {
  void *(*make)(void *, void *, void *);
  static int busy;
  if (program[GTA6_RESETTING] && !program[GTA6_RESETTING + 1])
    program[GTA6_RESETTING] = 0, program[GTA6_RESETTING + 1] = 1, busy = is("quick-sizes") ? 1 : 5;
  if (busy && !--busy) { /* the game makes its images again, at the size it is told */
    void (*scales)(void *);
    memcpy(&scales, program + GTA6_UPSCALER_VT_SCALES, 8);
    scales(program + GTA6_UPSCALER);
    const float *s = (const float *)(program + GTA6_SCALES);
    gta_w = (uint32_t)(3840 * s[0]), gta_h = (uint32_t)(2160 * s[0]);
    gta_out_w = (uint32_t)(3840 * s[1]), gta_out_h = (uint32_t)(2160 * s[1]);
    if (s[1] != 1 && (gta_w != 2560 || gta_out_w != 2560 || gta_out_h != 1440))
      puts("FAIL the game got odd scales");
    program[GTA6_RESETTING + 1] = 0;
  }
  gta6_frame(gta_w, gta_h, gta_out_w, gta_out_h, .25f, -.25f);
  if (spoil)
    images[0][6] = 2u << 20; /* compressed for reading only */
  memcpy(&make, program + GTA6_UPSCALER_VT_EXECUTE, 8);
  inputs[0x60] = (uint8_t)layer;
  uint64_t *shift = (uint64_t *)(program + GTA6_UPSCALER + 0x1c8), was = *shift;
  long ran = base_runs;
  uint32_t frames = loaded ? state()->frames : 0;
  int counted = loaded;
  int enlarges = gta_w != gta_out_w && layer;
  layer_told = 0;
  make(result, program + GTA6_UPSCALER, inputs);
  if (counted && state()->pictures && enlarges && base_runs != ran && layer_told)
    odd_layers++;
  if (counted && base_runs - ran + state()->frames - frames != 1)
    not_one_upscaler++;
  if (*shift != was + 1 || memcmp(result, program + GTA6_UPSCALER + 0x58, sizeof result))
    not_one_upscaler++;
}

/* Stellar Blade's: another thread reads the controller too, and must be left alone */
static void stellar_picture(void) {
  int (*pad)(int, void *);
  uint8_t data[0x100] = {0};
  own_pictures += !sb_picture(spoil);
  memcpy(&pad, program + g->hooks[g->nhooks - 1].off, 8);
  if (loaded)
    pad(1, data);
}

/* Pragmata's: other threads read the controller too, all of them for the same player */
static void pragmata_picture(void) {
  static int n;
  int (*pad)(int, void *);
  uint8_t data[0x100] = {0};
  if (!*(uint64_t *)(program + PG_POOL))
    return;
  if (loaded && PG_WORD(pg_asked, PG_ASKED_KIND) == PG_KIND_PSSR &&
      PG_WORD(pg_used, PG_USED_KIND) != PG_KIND_PSSR && (!state()->reset || state()->streak))
    pg_fail("QSSR starts with an old picture, or with old refusals");
  own_pictures += pg_picture(spoil);
  memcpy(&pad, program + g->hooks[g->nhooks - 1].off, 8);
  if (!loaded || ++n % 3)
    return;
  uint32_t step = PG_WORD(pg_asker, PG_ASKER_STEP), kind = PG_WORD(pg_used, PG_USED_KIND);
  for (int i = 0; i < 3; i++) /* as on the console */
    pad(1, data), pad_seen = *(uint32_t *)data;
  if (step != PG_ASKER_RESTS && PG_WORD(pg_asker, PG_ASKER_STEP) == PG_ASKER_RESTS &&
      (step || kind != PG_KIND_FSR1))
    pg_fail("QSSR was asked for in the middle of a change");
}

/* the heat haze's second image, one 64 KB block, with old data in one place */
static uint8_t *haze;
static struct {
  uint8_t texture[0x40], resource[0x40], view[0x40];
  uint32_t d[8];
} haze_parts;
static int is_haze(uint64_t at) {
  return (haze && at - (uint64_t)haze < 0x10000) || at - (uint64_t)&haze_parts < sizeof haze_parts;
}
static void haze_open(void) {
  uint32_t *d = haze_parts.d;
  haze = fixed(0x330000000000, 0x10000, 3);
  memset(haze + 0x3000, 0x5a, 0x1000);
  uint64_t at = (uint64_t)haze >> 8;
  d[0] = (uint32_t)at, d[1] = (uint32_t)(at >> 32) | 71u << 20 | (100u - 1) << 30;
  d[2] = (100 - 1) >> 2 | (60 - 1) << 14, d[3] = 9u << 28 | 27u << 20;
  *(void **)(program + GTA6_HAZE) = haze_parts.texture;
  *(void **)(haze_parts.texture + 8) = haze_parts.resource;
  *(void **)(haze_parts.resource + 0x28) = haze_parts.view;
  *(void **)(haze_parts.view + 0x18) = d;
}

static int32_t setting[2];
/* the smallest and largest drawing size: objects with their flags and two values inside */
static struct {
  void *table;
  uint64_t other[2];
  uint32_t flags, more[10];
  float values[2]; /* at 0x44 */
} drawn[2];
_Static_assert(__builtin_offsetof(__typeof__(drawn[0]), flags) == FF7R_SETTING_FLAGS, "layout");
static void set_drawn(void *object, const uint16_t *text, uint32_t by) {
  __typeof__(drawn[0]) *s = object;
  char plain[24] = "";
  for (int i = 0; i < 23 && text[i]; i++)
    plain[i] = (char)text[i];
  if (by < (s->flags & 0xff000000))
    return;
  s->values[0] = s->values[1] = strtof(plain, 0);
  s->flags = (s->flags & 0xffffff) | by;
}
/* the 2x2 blocks: a whole number, so it shares its "set" with the upscaler's setting */
static struct {
  void *table;
  uint64_t other[2];
  uint32_t flags, more;
  int32_t values[2];
} blocks;
static int has_blocks(int on) {
  return blocks.values[0] == on && blocks.values[1] == on && blocks.flags == 0x08000020;
}
static int is_drawn(float smallest) {
  return drawn[0].values[0] == smallest && drawn[0].flags == 0x0a000020 &&
         drawn[1].values[0] == (smallest == 40 ? 50 : 70.83f) && drawn[1].flags == 0x0a000020;
}
static void ff7r_picture(void) {
  /* a picture is begun some time before it is upscaled, so a new limit counts only later */
  static float limits[16];
  static unsigned n;
  limits[n++ % 16] = drawn[1].values[0];
  if (setting[0] != 2) {
    own_pictures++;
    return;
  }
  int (*dispatch)(void *, void *, void *);
  struct {
    void *at;
    uint32_t words, zero;
  } packet = {commands, 0x3800, 0};
  memcpy(&dispatch, program + FF7R_SLOT_PSSR + 8 * 8, 8);
  uint8_t *block = ff7r_block(&ff7r_scenes[1]);
  for (int i = 0; i < 16; i++)
    if (limits[i] > 50 && limits[i] < 71)
      *(uint32_t *)(block + 0xf0) = 2720, *(uint32_t *)(block + 0xf4) = 1536;
  *(float *)(block + 0x64) = 1, *(float *)(block + 0x68) = 25;
  if (spoil)
    *(uint32_t *)(block + 0xf0) = 3840; /* Graphics mode draws larger than QSSR takes */
  dispatch(0, &packet, block);
}

/* The game sets its own largest size again while QSSR is about to go on, once. After that a picture
 * must have had time to follow the new limit before it does. */
static int meddled;
static void meddle(void) {
  static int since, was_on;
  pssr1_state *s = (pssr1_state *)state();
  if (!meddled && s->prepared_at && s->common.pad_reads - s->prepared_at > 10) {
    meddled = 1;
    if (is_sh2) {
      sh2_settings[SH2_LARGEST].value = sh2_at_start[SH2_LARGEST].value;
      sh2_settings[SH2_LARGEST].flags = sh2_at_start[SH2_LARGEST].flags;
    } else
      drawn[1].values[0] = drawn[1].values[1] = 70.83f;
  }
  float largest = is_sh2 ? sh2_settings[SH2_LARGEST].value : drawn[1].values[0];
  since = largest > 50 ? 0 : since + 1;
  if (s->now && !was_on && since < 16)
    printf("FAIL QSSR goes on %d pictures after the limit\n", since);
  was_on = s->now != 0;
}

/* the player presses the switch again before QSSR is on: 1 = will, 2 = did */
static volatile int second_thought;
static void *picture_loop(void *none) {
  (void)none;
  while (running) {
    pthread_mutex_lock(&one_thread);
    if (is_sh2)
      own_pictures += !sh2_picture(spoil);
    else if (is_sb)
      stellar_picture();
    else if (is_pg)
      pragmata_picture();
    else
      is_gta ? gta_picture() : ff7r_picture();
    if (second_thought == 1 && loaded && ((pssr1_state *)state())->prepared_at)
      ((qb_state *)state())->want = 0, second_thought = 2;
    if (is("all") && loaded && !is_gta && !is_pg)
      meddle();
    pthread_mutex_unlock(&one_thread);
    game_frames++;
    usleep(400);
  }
  return 0;
}

static void set_method_value(void *object, const uint16_t *text, uint32_t by) {
  if (object == &blocks) {
    if (by < (blocks.flags & 0xff000000))
      return;
    blocks.values[0] = blocks.values[1] = text[0] - '0';
    blocks.flags = (blocks.flags & 0xffffff) | by;
  } else if (by == FF7R_METHOD_SET_BY)
    setting[0] = setting[1] = text[0] - '0';
}
static void ff7r_started(int pro, int module) {
  if (pro != 1 || module) {
    printf("     the start-up was told: pro %d, module %d\n", pro, module);
    return;
  }
  program[FF7R_STARTED] = 1;
  set_pointer(FF7R_UPSCALER_PTR, FF7R_UPSCALER);
  set_pointer(FF7R_UPSCALER, FF7R_UPSCALER_VT);
}
/* the start-up asks its two questions from the very places the real one does */
static void write_start_up(uint32_t start, uint32_t asks_pro, uint32_t asks_module,
                           void (*fn)(int, int)) {
  uint32_t pro = g->hooks[g->nhooks - 2].off, module = g->hooks[g->nhooks - 3].off;
  uint8_t *c = program + start;
  int32_t to = (int32_t)(asks_pro - 6 - (start + 6));
  c[0] = 0x53, c[1] = 0xe9, memcpy(c + 2, &to, 4); /* push rbx; jmp */
  c = program + asks_pro - 6;
  to = (int32_t)(pro - asks_pro);
  c[0] = 0xff, c[1] = 0x15, memcpy(c + 2, &to, 4); /* call *slot */
  c = program + asks_pro;
  to = (int32_t)(asks_module - 6 - (asks_pro + 12));
  memcpy(c, "\x89\xc3\xbf\x0b\x01\0\0\xe9", 8), memcpy(c + 8, &to, 4); /* mov ebx, eax; .. jmp */
  c = program + asks_module - 6;
  to = (int32_t)(module - asks_module);
  c[0] = 0xff, c[1] = 0x15, memcpy(c + 2, &to, 4);
  c = program + asks_module;
  memcpy(c, "\x89\xc6\x89\xdf\x48\xb8", 6), memcpy(c + 6, &fn, 8); /* mov esi, eax; mov edi, ebx */
  memcpy(c + 14, "\x5b\xff\xe0", 3);                               /* pop rbx; jmp rax */
}

/* PSSR's library is not loaded on a base console: its imports still lead to the program's own "link
 * me" stubs. Here they are made up, sixteen bytes each. */
static int is_pssr(const qb_hook *h) {
  return h->library && !strcmp(h->library, "libScePsml.sprx");
}
static uint32_t link_stub(const qb_hook *h) {
  return g->hooks[0].off / 2 + 16 * (uint32_t)(h - g->hooks) + 6;
}
static void write_link_stub(const qb_hook *h) {
  uint32_t at = link_stub(h);
  int32_t to = (int32_t)(h->off - at);
  program[at - 6] = 0xff, program[at - 5] = 0x25;
  memcpy(program + at - 4, &to, 4);
}
static uint32_t sdk_at(void) {
  return g->hooks[g->nhooks - 1].off + 0x3010 & ~7u;
}
static void write_sdk(void) {
  static const uint32_t ff7r[2] = {0x11590001, 0x09000040}, gta[2] = {0x10590001, 0x07000038};
  uint64_t size = 0x60;
  memcpy(program + sdk_at() - 16, &size, 8);
  memcpy(program + sdk_at() - 8, "ORBI\5\0\0", 8);
  memcpy(program + sdk_at(), is_gta ? gta : ff7r, 8);
}

static uint64_t function_for(const qb_hook *h) {
  if (!strcmp(h->nid, "YndgXqQVV7c"))
    return (uint64_t)real_pad;
  return !strcmp(h->nid, "tU5e3f9gSiU") ? (uint64_t)not_pro : (uint64_t)no_module;
}
/* the backport's "is this a Pro?" */
enum { ANSWERS_0 = 0x1ca13 };
static uint64_t stock_value(const qb_hook *h) {
  if (is_sh2 && h->may_answer_0 && !is_original)
    return (uint64_t)program + ANSWERS_0;
  if (is_pssr(h))
    return (uint64_t)program + link_stub(h);
  return h->library ? function_for(h) : (uint64_t)program + h->stock_off;
}

/* the game's code in the file cache; kept_size 0: it was not open yet */
static uint8_t scale_bytes[18], kept_scales[18], kept_size;
static int has_stock_scales(void) {
  return !memcmp(program + GTA6_SCALES_AT, (uint8_t[])GTA6_SCALES_STOCK, 18);
}
static void set_scales(uint64_t to) { /* as if the game had asked for them */
  memcpy(program + GTA6_SCALES, &to, 8);
}
static void make_game(void) {
  usual_free_memory = usual_free_memory ? usual_free_memory : console_free_memory;
  console_free_memory = usual_free_memory;
  static const uint32_t pool[] = GTA6_POOL_SIZE_AT;
  static void *object[1];
  if (is_gta) {
    gta6_open();
    gta_w = 1920, gta_h = 1080, gta_out_w = 3840, gta_out_h = 2160;
    /* what the console's file cache holds: "cached 0" is an older payload's pool, "cached 1" and
     * a second start our own */
    uint8_t size = is("cached") ? (number ? 0x85 - GTA6_POOL_LESS / 16 : 0x80) : 0x85;
    int ours = is("cached") || is("late-cached");
    memcpy(scale_bytes, ours ? (uint8_t[])GTA6_SCALES_OURS : (uint8_t[])GTA6_SCALES_STOCK, 18);
    if (kept_size)
      size = kept_size, memcpy(scale_bytes, kept_scales, 18);
    for (int i = 0; i < 10; i++)
      memcpy(program + pool[i], (uint8_t[8]){0, 0, 0xc0, size, 1}, 8);
    memcpy(program + GTA6_SCALES_AT, scale_bytes, 18);
    haze_open();
  } else {
    program = fixed(0x300000000000, 0xeb00000, 7);
    commands = fixed(0x320000000000, WORDS * 4, 3);
    memcpy(program + ANSWERS_0, "\x31\xc0\xc3", 3);
    if (is_sh2) {
      sh2_open();
      write_start_up(sh2->start, sh2->asks_pro, sh2->asks_module, sh2_started);
    } else if (is_sb) {
      sb_plain = is("plain-textures");
      sb_open(is("graphic-first") ? M_GRAPHIC : M_BALANCED);
    } else if (is_pg) {
      pg_open();
      pg_no_shaders = is("no-shaders");
      if (is("cached") || is("late-cached"))
        memcpy(program + PG_BUDGET_AT, (uint8_t[])PG_BUDGET_OURS, 18);
    } else {
      write_start_up(FF7R_START, FF7R_ASKS_PRO, FF7R_ASKS_MODULE, ff7r_started);
      set_method_value(0, u"0", FF7R_METHOD_SET_BY);
      void *set = set_method_value, *p[2] = {object, setting};
      memcpy(program + FF7R_METHOD_VT + FF7R_METHOD_SET, &set, 8);
      object[0] = program + FF7R_METHOD_VT;
      memcpy(program + FF7R_METHOD, p, 16);
      blocks.table = program + FF7R_METHOD_VT;
      blocks.flags = 0x08000020;
      blocks.values[0] = blocks.values[1] = 1;
      void *b[2] = {&blocks, blocks.values};
      memcpy(program + FF7R_BLOCKS, b, 16);
      set = set_drawn;
      memcpy(program + FF7R_DECIMAL_VT + FF7R_METHOD_SET, &set, 8);
      for (int i = 0; i < 2; i++) {
        drawn[i].table = program + FF7R_DECIMAL_VT;
        drawn[i].flags = 0x0a000020; /* more important than we are */
        drawn[i].values[0] = drawn[i].values[1] = i ? 70.83f : 50;
        void *q[2] = {&drawn[i], drawn[i].values};
        memcpy(program + (i ? FF7R_LARGEST : FF7R_SMALLEST), q, 16);
      }
      *(uint32_t *)(thread_pointer() - 0x60) = 2;
    }
  }
  write_sdk();
  for (int i = 0; i < g->nhooks; i++) {
    uint64_t v = stock_value(&g->hooks[i]);
    if (is_pssr(&g->hooks[i]))
      write_link_stub(&g->hooks[i]);
    memcpy(program + g->hooks[i].off, &v, 8);
  }
  /* before our library is loaded nothing else is needed from the real ones */
  agent_code a = {g->image.text, g->image.rodata, (uint32_t)g->image.text_len,
                  (uint32_t)g->image.rodata_len};
  console_open(&con, libraries, &a);
}

/* Our agent asks the CPU for the thread's block (%fs:0); here it gets one of ours. */
static void replace_thread_pointer(void) {
  uint8_t *q = con.qssr, *t = thread_pointer();
  int n = 0;
  for (uint32_t i = QSSR_TEXT_ROOM; i < QSSR_TEXT_ROOM_END - 9; i++) {
    uint8_t *c = q + i;
    if (c[0] != 0x64 || (c[1] & 0xfb) != 0x48 || c[2] != 0x8b || (c[3] & 0xc7) != 4 ||
        c[4] != 0x25 || *(uint32_t *)(c + 5))
      continue;
    int32_t to = (int32_t)(QSSR_TEXT_ROOM_END - 8 - (i + 7));
    c[0] = c[1], c[1] = 0x8b, c[2] = c[3] & 0x38 | 5;
    memcpy(c + 3, &to, 4), c[7] = c[8] = 0x90;
    n++;
  }
  memcpy(q + QSSR_TEXT_ROOM_END - 8, &t, 8);
  if (!n)
    check(0, "the thread's block could be replaced");
}

static pthread_t loops[2];
static void open_game(void) {
  make_game();
  replace_thread_pointer();
  opened = running = 1;
  pthread_create(&loops[0], 0, controller_loop, 0);
  pthread_create(&loops[1], 0, picture_loop, 0);
}

/* ---- system functions the payload has called inside the game ---- */

static int sys_attr_init(void **a) {
  *a = malloc(sizeof(pthread_attr_t));
  return pthread_attr_init(*a);
}
static int sys_attr_stack(void **a, size_t n) {
  return pthread_attr_setstacksize(*a, n);
}
static int sys_attr_end(void **a) {
  return pthread_attr_destroy(*a);
}
static int sys_create(pthread_t *id, void **a, void *(*fn)(void *), void *arg) {
  while (is("slow-thread"))
    sleep(1);
  return is("no-thread") ? 35 : pthread_create(id, a ? *a : 0, fn, arg);
}
static uint64_t direct_size(void) {
  return con.direct_memory;
}
static int mounted, was_shown;
static int sys_load(const char *path, uint64_t n, void *arg, uint32_t flags, void *opt,
                    int *started) {
  (void)n, (void)arg, (void)flags, (void)opt;
  if (is("refused-library"))
    return (int)0x80020063;
  if (is("stuck-load") || is("blind"))
    for (;;)
      sleep(1);
  if (strcmp(path, "/qssrbridge/libScePsmlMfsr2b.sprx") || !mounted)
    return (int)0x80020002;
  *started = 0;
  loaded = 1;
  return 0x77;
}

/* ---- the payload's view of it ---- */

static int writes, fail_from, fail_to;
static uint64_t order[4096];
static int is_library(uint64_t at) {
  return loaded && at >= (uint64_t)con.qssr && at < (uint64_t)con.qssr + 0xe4000;
}
static int is_program(uint64_t at) {
  return program && at >= (uint64_t)program && at < (uint64_t)program + 0xe7c8000 + 0x338000;
}
static int is_agc(uint64_t at) {
  return at >= (uint64_t)con.agc && at < (uint64_t)con.agc + con.agc_size;
}
static int data_read(uint64_t at, void *to, size_t n) {
  if (is("closed-early") && opened && !running)
    return -1;
  if (!opened || (!is_program(at) && !is_library(at) && !is_agc(at) && !is_haze(at)))
    return -1;
  memcpy(to, (void *)at, n);
  return 0;
}
static int data_write(uint64_t at, const void *from, size_t n) {
  if (!opened || (!is_program(at) && !is_library(at) && !is_haze(at)))
    return -1;
  if (writes < 4096)
    order[writes] = at;
  writes++;
  if (is("rollback") && at == (uint64_t)program + GTA6_SCALES_AT && writes == 11)
    set_scales(0x3f2aaaab3f2aaaab); /* the game asked just before */
  if (is("closed-early") && writes > number)
    running = 0; /* between two looks of the payload */
  if (is("closed-early") && !running)
    return -1;
  if (fail_from && writes >= fail_from && writes <= fail_to)
    return -1;
  if (n == 8 && !(at & 7))
    __atomic_store_n((uint64_t *)at, *(const uint64_t *)from, __ATOMIC_RELEASE);
  else
    memcpy((void *)at, from, n);
  return 0;
}
const qb_memory process_data = {data_read, data_write};
const qb_memory process_code = {data_read, data_write};

/* firmware.c has its own tests; here the first one that is new only has to be waited for */
static firmware_facts firmware = {.version = "13.00"};
static int waited_for_firmware;
const firmware_facts *firmware_look(void) {
  if (is("new-firmware"))
    firmware.state = waited_for_firmware ? FIRMWARE_PASSED : FIRMWARE_NEW;
  return &firmware;
}
int firmware_allows(void) {
  return firmware_look()->state != FIRMWARE_NEW;
}
void firmware_wait(void) {
  waited_for_firmware++;
  if (opened)
    puts("FAIL a game was touched before the firmware was looked at");
}
int firmware_asks(void) {
  static int is_asked;
  return is("new-firmware") && !is_asked++;
}
void firmware_again(void) {
}

const char *firmware_suits_game(unsigned *stand_ins, int *is_certain) {
  *stand_ins = getenv("STAND_INS") ? (unsigned)atoi(getenv("STAND_INS")) : 0;
  *is_certain = is("old-graphics");
  if (is("closed-in-check"))
    running = 0;
  return is("old-graphics")      ? "too old for QSSR"
         : is("closed-in-check") ? "the game was closed"
         : is("unsure")          ? "can't be read"
                                 : 0;
}

static int refused_is_open, looked_while_refused;
static int is_other_region; /* the game has the title id of another region */
int process_find(const char *const *titles, char title[TITLE_LEN + 1], char other[TITLE_LEN + 1]) {
  static int asked;
  other[0] = 0;
  looked_while_refused |= refused_is_open;
  if (++asked < 5)
    return 0;
  if (asked < 10) {
    strcpy(other, "PPSA00000");
    return 0;
  }
  int known = 0;
  for (int i = 0; titles[i]; i++)
    known |= !strcmp(titles[i], is_other_region ? g->other_titles[0] : g->title);
  if (!opened)
    open_game();
  if (is_gta && (is("late") || is("late-cached")))
    program[GTA6_POOL] = 1;
  if (is_pg && (is("late") || is("late-cached")))
    program[PG_POOL] = 1;
  if (is("late-scales"))
    set_scales(0x3f2aaaab3f2aaaab);
  if (is("late-cached"))
    set_scales(0x3f8000003f000000);
  if (is("other-version") || is("new-version"))
    program[is_gta ? 0xc7a3e1 + 3 : g->hooks[2].off] ^= 1;
  if (is("other-code"))
    program[g->checks[number].off + 7] ^= 1;
  if (is("other-mod")) {
    void *theirs = on_execute;
    memcpy(program + g->hooks[0].off, &theirs, 8);
  }
  if (is("no-sdk"))
    program[sdk_at() - 8] ^= 1;
  if (is("other-agc"))
    con.agc[con.agc_init - (uint64_t)con.agc + 0x56] ^= 1;
  if (is("second-agc")) {
    qb_agc_places p;
    if (!agc_find(&process_code, (uint64_t)con.agc, con.agc_init, &p))
      *(uint32_t *)(con.agc + p.second) = 10; /* a second AGC version, as an older game leaves it */
  }
  if (is("used-spare"))
    program[g->spare_off + QB_SPARE_LEN - 1] = 1;
  strcpy(title, is_other_region ? g->other_titles[0] : g->title);
  return known ? 1234 : 0;
}
void process_choose(int pid, const char *title) {
  (void)pid, (void)title;
}
int process_alive(void) {
  static int n;
  if (is("flaky") && ++n % 3)
    return -1;
  if (is("blind") && mounted)
    return -1;
  return running;
}
int process_is_whole(void) {
  return running;
}
int process_read_code(uint64_t at, void *to, size_t n) {
  return process_code.read(at, to, n);
}
int process_was_closed(void) {
  return !crashed;
}
int process_look(process_facts *f) {
  static int n;
  n++;
  *f = (process_facts){.base = (uint64_t)program, .imports = g->imports, .has_libraries = 1};
  strcpy(f->system_folder, "abc");
  f->has_own_qssr = is("own-qssr");
  f->has_our_qssr = is("our-qssr");
  if (is("other-imports"))
    f->imports += 1000;
  /* no list, a wrong number, no list, the same wrong number, another; from then on the right one */
  if (is("changing-look") && n <= 5)
    f->imports += n == 5 ? 2000 : 1000;
  return is("no-look") || (is("changing-look") && (n == 1 || n == 3)) ? -1 : 0;
}
int process_look_pid(int pid, process_facts *f) {
  (void)pid; /* the test has one game */
  return process_look(f);
}
int process_pid_of(const char *title) {
  const char *ours = is_other_region ? g->other_titles[0] : g->title;
  return running && !strcmp(title, ours) ? 1234 : 0;
}
uint64_t process_base(void) {
  static int n;
  if (is("flaky") && ++n < 20)
    return 0;
  return (uint64_t)program;
}
int process_import_is(uint32_t off, const char *nid) {
  for (int i = 0; i < g->nhooks; i++)
    if (g->hooks[i].off == off)
      return !strcmp(g->hooks[i].nid, nid);
  return 0;
}
uint32_t process_import_find(const char *nid) {
  for (int i = 0; i < g->nhooks; i++)
    if (g->hooks[i].nid && !strcmp(g->hooks[i].nid, nid))
      return g->hooks[i].off;
  return 0;
}
uint32_t process_code_len(void) {
  return is("new-version") ? 0x2345678 : 0;
}
int process_describe(char *version, size_t room) {
  snprintf(version, room, "%s", is("new-version") ? "09.999.000" : g->version);
  return 0;
}
uint64_t process_function(const char *library, const char *nid) {
  static const struct {
    const char *nid;
    void *fn;
  } kernel[] = {{"OxhIB8LB-PQ", sys_create},
                {"+U1R4WtXvoc", pthread_detach},
                {"1jfXLRVzisc", usleep},
                {"wtkt-teR1so", sys_attr_init},
                {"2Q0z6rnBrTE", sys_attr_stack},
                {"zHchY8ft5pk", sys_attr_end},
                {"pO96TwzOm5E", direct_size},
                {"wzvqT4UqKX8", sys_load},
                {"C0f7TJcbfac", console_available},
                {"rTXw65xmLIA", console_allocate},
                {"WFcfL2lzido", console_query}};
  for (unsigned i = 0; i < sizeof kernel / sizeof *kernel; i++)
    if (!strcmp(kernel[i].nid, nid))
      return (uint64_t)kernel[i].fn;
  if (!strcmp(library, "libSceAgc.sprx"))
    return con.agc_init;
  for (int i = 0; i < g->nhooks; i++)
    if (g->hooks[i].library && !strcmp(g->hooks[i].library, library) &&
        !strcmp(g->hooks[i].nid, nid) && !is_pssr(&g->hooks[i]))
      return function_for(&g->hooks[i]);
  return 0;
}
uint64_t process_library(const char *library) {
  (void)library;
  return (uint64_t)con.agc;
}
uint64_t process_module(uint32_t handle) {
  return handle == 0x77 ? (uint64_t)con.qssr : 0;
}
uint64_t process_module_function(uint32_t handle, const char *nid) {
  static const struct {
    const char *nid;
    uint32_t off;
  } e[] = {{"P8Nv6GNg6Ik", 0xe0},  {"qK6Ll0jePDs", 0xd0},  {"xzuzGRZyEtc", 0xf0},
           {"gSu+8EdfrVI", 0x100}, {"TYJO30eBgDU", 0x120}, {"+f2lu7RLR8w", 0x110},
           {"uRTsFXYzZDM", 0x150}};
  (void)handle;
  for (unsigned i = 0; i < 7; i++)
    if (!strcmp(e[i].nid, nid))
      return (uint64_t)con.qssr + e[i].off;
  return 0;
}
static int protection = 3;
int process_protection(uint64_t at, uint64_t len) {
  static int n;
  (void)at, (void)len;
  return is("flaky") && ++n % 4 ? -1 : protection;
}
void process_make_executable(uint64_t at, uint64_t len) {
  (void)at, (void)len;
  protection |= 4;
}
long process_stack_left(uint64_t at) {
  static int n;
  if (is("flaky") && loaded && ++n % 5)
    return 0;
  return at ? (is("small-stack") && loaded ? 0x4000 : 0x7f000) : 0;
}

int mount_find(const char *title, const char *folder) {
  (void)folder; /* the sandbox has the name of the title that runs */
  return strcmp(title, is_other_region ? g->other_titles[0] : g->title) ? -1 : 0;
}
int mount_show(const char *folder, const char *name) {
  (void)folder;
  mounted = !strcmp(name, "qssrbridge");
  was_shown = 1;
  return is("no-mount") ? -1 : 0;
}
int mount_remove(void) {
  if (is("left-mount") && was_shown)
    return -1;
  mounted = 0;
  return 0;
}

/* ---- log, clock, end ---- */

static void act(void);
static uint64_t real_us(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}
uint64_t now_ms(void) {
  return real_us() * FASTER / 1000;
}
void sleep_ms(int ms) {
  usleep((useconds_t)(ms * 1000 / FASTER + 1));
  act();
}
static char logged_effect[128];
static int effects_logged, told_cached;
void say(const char *format, ...) {
  va_list a;
  told_cached |= strstr(format, "had kept it") != 0;
  if (strstr(format, "extra layer %u")) {
    va_start(a, format);
    vsnprintf(logged_effect, sizeof logged_effect, format, a);
    va_end(a);
    effects_logged++;
  }
  if (!getenv("SHOW"))
    return;
  va_start(a, format);
  printf("     | ");
  vprintf(format, a);
  printf("\n");
  va_end(a);
}
void tell(const char *format, ...) {
  va_list a;
  va_start(a, format);
  vsnprintf(last_told, sizeof last_told, format, a);
  va_end(a);
  strlcat(all_told, last_told, sizeof all_told);
  strlcat(all_told, "\n", sizeof all_told);
  say("SHOWN %s", last_told);
}
_Noreturn void session_leave(int code) {
  left_with = code;
  longjmp(out, 1);
}

/* ---- what happens during a run ---- */

static const qb_state *state(void) {
  return (const qb_state *)(con.qssr + QSSR_STATE);
}
static int told(const char *text) {
  return strstr(all_told, text) != 0;
}
static int unexpected_at_start, went_on;
/* The game ends by itself: had it been going on until now? */
static long f, r;
static void close_game(void) {
  if (!f) {
    f = game_frames, r = game_reads;
    usleep(50000);
  }
  went_on = game_frames > f && game_reads > r;
  running = 0;
}
/* also who set them last, or the game could not change them any more */
static int settings_are_back(void) {
  int same = 1;
  for (int i = 0; i <= SH2_ENABLED; i++) {
    float d = sh2_settings[i].value - sh2_at_start[i].value;
    same &= d < 1e-5f && d > -1e-5f && sh2_settings[i].flags == sh2_at_start[i].flags;
  }
  return same;
}
/* the game changes its settings by itself while QSSR is on */
static int is_own_change(void) {
  return is("game-off") || is("other-mode") || is("stubborn") || is("game-on");
}
static int own_change_done;
static void own_change(uint64_t t) {
  static int step;
  static uint64_t at;
  const sh2_setting *size = &sh2_settings[SH2_SCREEN_PERCENTAGE];
  if (step == 0 && loaded && state()->frames > 50 && told("QSSR ON")) {
    step = 1, at = t;
    game_does = is("stubborn") ? SH2_LOCKED_MODE : is("other-mode") ? SH2_OTHER_MODE : SH2_PSSR_OFF;
  }
  if (is("game-on") && step == 1 && t - at > 8000) {
    check(!sh2_plug_in_on, "the game switched it off");
    step = 11, at = t, game_does = SH2_PSSR_ON;
  }
  if (step == 11 && t - at > 8000) {
    check(sh2_plug_in_on && state()->drawing, "the game switched it on again: QSSR draws");
    step = 12, at = t, buttons = L3_LEFT;
  }
  if (step == 12 && t - at > 1000)
    buttons = 0;
  if (step == 12 && t - at > 8000) {
    check(!sh2_plug_in_on && settings_are_back(), "the button: off, with the game's own settings");
    close_game();
    step = 9, own_change_done = 1;
  }
  if (step == 1 && t - at > 8000 && !is("other-mode")) {
    check(!sh2_plug_in_on && !state()->drawing, "QSSR is off");
    check(told(is("stubborn") ? "QSSR stays off" : "QSSR off"), "and the user is told");
    check(is("stubborn") ? size->value == 77 : settings_are_back(),
          "the game has its own settings back");
    close_game();
    step = 9, own_change_done = 1;
  } else if (step == 1 && t - at > 8000) {
    check(size->value == 50 && sh2_plug_in_on && state()->drawing, "QSSR goes on at half size");
    step = 2, at = t, buttons = L3_LEFT;
  }
  if (step == 2 && t - at > 1000)
    step = 3, at = t, buttons = 0;
  if (step == 3 && t - at > 8000) {
    check(size->value == 77 && size->flags == 0x0a000020 &&
              sh2_settings[SH2_DYNAMIC_RESOLUTION].value == 1,
          "switched off: the game has the mode it chose meanwhile");
    close_game();
    step = 9, own_change_done = 1;
  }
}
/* and in less usual orders: each step is what is done, then what must hold eight seconds later */
static int is_odd_order(void) {
  return is("off-and-mode") || is("mode-while-off") || is("on-and-mode") || is("early-on") ||
         is("mode-then-on") || is("two-modes");
}
static void odd_order(uint64_t t) {
  static int step;
  static uint64_t at;
  const sh2_setting *size = &sh2_settings[SH2_SCREEN_PERCENTAGE];
  if (step == 0 && loaded && is("early-on") && state()->step == QB_READY)
    step = 4, at = t, game_does = SH2_PSSR_ON;
  if (step == 0 && loaded && state()->frames > 50 && told("QSSR ON")) {
    step = is("off-and-mode") ? 6 : 1, at = t;
    if (step == 6)
      game_does = SH2_OFF_AND_MODE;
    else if (is("mode-then-on") || is("two-modes"))
      game_does = SH2_OTHER_MODE, step = 7;
    else
      buttons = L3_LEFT;
  }
  if (buttons && t - at > 1000)
    buttons = 0;
  float newest = is("off-and-mode") || is("two-modes") ? 88 : 77;
  if (!step || t - at < 8000)
    return;
  at = t;
  if (step == 1) {
    check(settings_are_back(), "switched off: the game has its own settings");
    game_does = is("on-and-mode") ? SH2_ON_AND_MODE : SH2_OTHER_MODE;
    step = is("on-and-mode") ? 4 : 2;
  } else if (step == 7) {
    check(size->value == 50 && state()->drawing, "QSSR goes on at half size");
    if (is("two-modes"))
      game_does = SH2_OFF_AND_MODE, step = 6;
    else
      buttons = L3_LEFT, step = 2;
  } else if (step == 2) {
    game_does = SH2_PSSR_ON, step = 4;
  } else if (step == 4) {
    check(sh2_plug_in_on && state()->drawing && size->value < 60, "on by the game: QSSR draws");
    buttons = L3_LEFT, step = is("early-on") ? 5 : 6;
  } else if (step >= 5) {
    check(!sh2_plug_in_on, "PSSR is off");
    check(step == 5 ? settings_are_back() : size->value == newest,
          "the game has its newest settings");
    close_game();
    own_change_done = 1;
  }
}
/* Stellar Blade: what the game does, or 100 for our button, and then what must hold */
enum { BUTTON = 100, BUTTON_BREAK_IN, IS_ON = 1, IS_OFF, WAITS, IS_OUT, ANY };
typedef struct {
  int does, then;
} sb_step;
static const struct {
  const char *name;
  sb_step steps[16];
} sb_scenarios[] = {
    {"modes",
     {{SB_TO_GRAPHIC, WAITS},
      {SB_TO_BALANCED, IS_ON},
      {SB_TO_PERFORMANCE, WAITS},
      {SB_TO_GRAPHIC, WAITS},
      {SB_TO_BALANCED, IS_ON},
      {SB_TO_BALANCED, IS_ON},
      {BUTTON, IS_OFF}}},
    {"photo",
     {{SB_TO_PHOTO, WAITS},
      {SB_FROM_PHOTO, IS_ON},
      {BUTTON, IS_OFF},
      {SB_TO_PHOTO, IS_OFF},
      {SB_FROM_PHOTO, IS_OFF},
      {BUTTON, IS_ON},
      {SB_TO_PHOTO, WAITS},
      {BUTTON, IS_OFF},
      {SB_FROM_PHOTO, IS_OFF}}},
    {"off-elsewhere",
     {{SB_TO_PERFORMANCE, WAITS},
      {BUTTON, IS_OFF},
      {SB_TO_BALANCED, IS_OFF},
      {SB_TO_GRAPHIC, IS_OFF},
      {BUTTON, WAITS},
      {SB_TO_BALANCED, IS_ON},
      {BUTTON, IS_OFF}}},
    {"graphic-first", {{SB_NOTHING, WAITS}, {SB_TO_BALANCED, IS_ON}, {BUTTON, IS_OFF}}},
    {"break-in", {{SB_BREAK_IN, IS_ON}, {SB_BREAK_IN, IS_ON}, {BUTTON, IS_OFF}}},
    {"locked", {{SB_LOCK, IS_OUT}}},
    {"break-in-leaving", {{BUTTON_BREAK_IN, IS_OFF}, {BUTTON, IS_ON}, {BUTTON_BREAK_IN, IS_OFF}}},
    {"plain-textures", {{BUTTON, IS_OFF}, {BUTTON, IS_ON}, {SB_TO_GRAPHIC, WAITS}}},
    {"film",
     {{SB_FILM, ANY},
      {BUTTON, ANY},
      {BUTTON, ANY},
      {SB_FILM_END, ANY},
      {SB_NOTHING, IS_ON},
      {BUTTON, IS_OFF},
      {SB_FILM, ANY},
      {BUTTON, ANY},
      {SB_NOTHING, ANY},
      {SB_NOTHING, ANY},
      {SB_FILM_END, ANY},
      {SB_NOTHING, IS_ON},
      {BUTTON, IS_OFF},
      {SB_TO_GRAPHIC, IS_OFF}}},
};
static const sb_step *sb_scenario(void) {
  for (unsigned i = 0; is_sb && i < sizeof sb_scenarios / sizeof *sb_scenarios; i++)
    if (is(sb_scenarios[i].name))
      return sb_scenarios[i].steps;
  return 0;
}
static int sb_draws(void) {
  uint32_t frames = state()->frames;
  usleep(20000);
  return state()->frames > frames && state()->drawing && state()->width == 1920 &&
         state()->height == 1080 && !state()->refused;
}
static void sb_check(int then) {
  if (then == ANY)
    return;
  if (then == IS_ON) {
    check(sb_draws(), "QSSR draws, at 1920x1080");
    return;
  }
  check(!sb_draws(), then == WAITS ? "QSSR waits in this mode" : "QSSR is off");
  check(sb_is_back(), "every setting is as in a game without QSSR");
  check(then == WAITS ? state()->want && told("QSSR waits") : !state()->want, "the switch fits");
  if (then == IS_OUT)
    check(told("QSSR stays off"), "and the user is told why");
}
static void sb_follow(const sb_step *steps, uint64_t t) {
  static int n;
  static uint64_t at;
  int ready = is("graphic-first") ? state()->step == QB_READY : told("QSSR ON");
  if ((!at && !ready) || (at && t - at < 1000))
    return;
  buttons = 0;
  if (at && t - at < 40000)
    return;
  if (at)
    sb_check(steps[n++].then);
  if (n == 16 || !steps[n].then) {
    close_game();
    own_change_done = 1;
    return;
  }
  at = t;
  buttons = steps[n].does >= BUTTON ? L3_LEFT : 0;
  sb_break_in_leaving = steps[n].does == BUTTON_BREAK_IN;
  game_does = buttons ? 0 : steps[n].does;
}
/* two hundred of those in any order and at any moment, then off */
static void sb_random(uint64_t t) {
  static int n;
  static uint64_t next;
  static uint32_t seed;
  if ((!next && !told("QSSR ON")) || t < next)
    return;
  if (n < 200) {
    seed = seed ? seed * 1103515245 + 12345 : (uint32_t)number * 7919 + 1;
    uint32_t dice = seed >> 16;
    if (buttons)
      buttons = 0;
    else if (dice % 3)
      game_does =
          dice / 3 % 9 < 2 ? SB_FILM + (int)(dice / 3 % 9) : 1 + (int)(dice / 27 % SB_BREAK_IN);
    else
      buttons = L3_LEFT;
    next = t + 100 + dice % 7 * (dice % 5) * 150;
  } else if (n == 200) {
    buttons = 0, game_does = SB_FILM_END, next = t + 3000;
  } else if (n == 201) {
    buttons = state()->want ? L3_LEFT : 0, next = t + 1000;
  } else if (n == 202) {
    buttons = 0, next = t + 40000;
  } else {
    sb_check(IS_OFF);
    check(!state()->refused && !state()->tripped, "and no frame was refused");
    close_game();
    own_change_done = 1;
  }
  n++;
}

/* Pragmata: the same, with 4 seconds for each step */
static const struct {
  const char *name;
  sb_step steps[12];
} pg_scenarios[] = {
    {"options",
     {{PG_OTHER_QUALITY, IS_ON},
      {BUTTON, IS_OFF},
      {PG_OTHER_QUALITY, IS_OFF},
      {BUTTON, IS_ON},
      {PG_ASKS_AGAIN, IS_ON},
      {PG_NO_UPSCALER, IS_ON},
      {BUTTON, IS_OFF},
      {PG_NO_UPSCALER, IS_OFF}}},
    {"not-4k",
     {{PG_NOT_4K, WAITS},
      {PG_IN_4K, IS_ON},
      {BUTTON, IS_OFF},
      {PG_NOT_4K, IS_OFF},
      {BUTTON, WAITS},
      {PG_IN_4K, IS_ON},
      {BUTTON, IS_OFF}}},
    {"film",
     {{BUTTON, IS_OFF},
      {PG_FILM, ANY},
      {BUTTON, ANY},
      {PG_FILM_END, ANY},
      {PG_NOTHING, IS_ON},
      {PG_FILM, ANY},
      {BUTTON, ANY},
      {PG_FILM_END, IS_OFF}}},
};
static const sb_step *pg_scenario(void) {
  for (unsigned i = 0; is_pg && i < sizeof pg_scenarios / sizeof *pg_scenarios; i++)
    if (is(pg_scenarios[i].name))
      return pg_scenarios[i].steps;
  return 0;
}
enum { PG_DRAWN_W = 1536, PG_DRAWN_H = 864 };
static int pg_draws(void) {
  uint32_t frames = state()->frames;
  usleep(20000);
  return state()->frames > frames && state()->drawing && state()->width == PG_DRAWN_W &&
         state()->height == PG_DRAWN_H && !state()->refused;
}
static void pg_check(int then) {
  if (then == ANY)
    return;
  if (then == IS_ON) {
    check(pg_draws(), "QSSR draws, at the size of its quality");
    return;
  }
  check(!pg_draws(), then == WAITS ? "QSSR waits" : "QSSR is off");
  check(pg_is_back(), "the game has its own upscaler, as without QSSR");
  check(then == WAITS ? state()->want && told("QSSR waits") : !state()->want, "the switch fits");
}
static void pg_follow(const sb_step *steps, uint64_t t) {
  static int n;
  static uint64_t at;
  if ((!at && !told("QSSR ON")) || (at && t - at < 1000))
    return;
  buttons = 0;
  if (at && t - at < 40000)
    return;
  if (at)
    pg_check(steps[n++].then);
  if (n == 12 || !steps[n].then) {
    close_game();
    own_change_done = 1;
    return;
  }
  at = t;
  buttons = steps[n].does == BUTTON ? L3_LEFT : 0;
  game_does = buttons ? 0 : steps[n].does;
}
static void pg_random(uint64_t t) {
  static int n;
  static uint64_t next;
  static uint32_t seed;
  if ((!next && !told("QSSR ON")) || t < next)
    return;
  if (n < 200) {
    seed = seed ? seed * 1103515245 + 12345 : (uint32_t)number * 7919 + 1;
    uint32_t dice = seed >> 16;
    if (buttons)
      buttons = 0;
    else if (dice % 3)
      game_does = 1 + (int)(dice / 3 % PG_FILM_END);
    else
      buttons = L3_LEFT;
    next = t + 100 + dice % 7 * (dice % 5) * 150;
  } else if (n == 200) {
    buttons = 0, game_does = PG_IN_4K, next = t + 3000;
  } else if (n == 201) {
    game_does = PG_FILM_END, next = t + 3000;
  } else if (n == 202) {
    buttons = state()->want ? L3_LEFT : 0, next = t + 1000;
  } else if (n == 203) {
    buttons = 0, next = t + 40000;
  } else {
    pg_check(IS_OFF);
    check(!state()->refused && !state()->tripped, "and no frame was refused");
    close_game();
    own_change_done = 1;
  }
  n++;
}
/* PSSR's GPU programs are not in the game's files: it goes back to its own, and in the end stays */
static void pg_no_picture(uint64_t t) {
  const pg_state *s = (const pg_state *)state();
  static uint64_t at;
  static int seen;
  if (!seen && s->no_picture) {
    seen = 1;
    printf("     the first wait: %ld pictures\n", pg_by_nobody);
    check(pg_by_nobody < 50,
          "the first wait for a picture is short"); /* about 38; twice that with the long one */
  }
  if (!at && s->gave_up && !s->pssr.common.want)
    at = t;
  static uint64_t again;
  if (again) {
    if (t - again > 500)
      buttons = 0;
    if (t - again < 8000)
      return;
    check(s->no_picture && s->no_picture < 4 && state()->want, "the button tries again at once");
    close_game();
    own_change_done = 1;
    return;
  }
  if (!at || t - at < 20000)
    return;
  check(pg_is_back() && !state()->frames, "without a picture the game gets its own upscaler back");
  check(told("got no picture to draw"), "and the user is told");
  check(told("still waiting"), "and was told before that it waits");
  if (!again) { /* the button tries at once, not after the long rest */
    again = t, buttons = L3_LEFT;
    return;
  }
}

/* The settings page, asked where the payload answers it. "page": every setting, two at once,
 * together with the button. "page-first": at the
 * first answer after the start. "page-early": before QSSR is ready. "page-last": as the game
 * closes; the next one
 * ("page-next") gets none of it. */
static int is_page(void) {
  return is("page") || is("page-first") || is("page-early") || is("page-last") || is("page-next");
}
static int page_says(const char *what) {
  static char json[12288];
  size_t n = menu_json(json, sizeof json);
  char *live = strstr(json, "\"live\"");
  if (n != strlen(json) || !n || !live)
    return 0;
  /* the game's own part, then what is live of it */
  char start[40];
  snprintf(start, sizeof start, "{\"title\":\"%s\"", g->title);
  char *game = strstr(json, start), *end = game ? strchr(game, '}') : 0;
  if (!end)
    return 0;
  *end = 0;
  int is = strstr(game, what) || strstr(live, what);
  *end = '}';
  return is;
}
static int in_the_file(const char *what) {
  char text[2048], *line;
  FILE *f = fopen("settings.txt", "r");
  size_t n = f ? fread(text, 1, sizeof text - 1, f) : 0;
  if (f)
    fclose(f);
  text[n] = 0;
  line = strstr(text, g->title);
  if (line)
    line[strcspn(line, "\n")] = 0;
  return line && strstr(line, what);
}
static int page_set(const char *name, int value) {
  return menu_set(g->title, name, value) == MENU_DONE;
}
static void page_end(void) {
  own_change_done = 1;
  close_game();
}
static void page(void) {
  static uint64_t at, ready_at;
  static int part;
  static uint32_t frames, presses;
  uint64_t t = now_ms();
  if (!running || !loaded)
    return;
  const qb_state *s = state();
  if (s->step != QB_READY)
    ready_at = 0;
  else if (!ready_at)
    ready_at = t;
  if (is("page-first")) {
    if (!part) {
      check(page_set("on", 0) && page_says("\"on\":0"), "asked at the first moment");
      part = 1, at = t;
    }
    if (ready_at && t - ready_at > 15000) {
      check(!s->want && !s->drawing && page_says("\"on\":0") && in_the_file("qssr=off"),
            "it is not lost");
      check(page_set("sharpness", 20) && in_the_file("qssr=off sharpness=20"),
            "nor by the next change");
      page_end();
    }
    return;
  }
  if (!page_says("live"))
    return;
  if (is("page-early")) {
    if (!part)
      check(page_set("sharpness", 60) && page_set("on", 0) && page_says("\"waits\":1"),
            "asked before QSSR is ready"),
          part = 1, at = t;
    if (part && ready_at && t - ready_at > 15000) {
      check(!s->want && !s->drawing && s->sharpness == 6 && page_says("\"waits\":0"),
            "it is done once QSSR is ready");
      page_end();
    }
    return;
  }
  if (s->step != QB_READY || s->frames < 20 || !told("QSSR ON"))
    return;
  at = at ? at : t;
  if (is("page-next")) {
    if (t - at < 5000)
      return;
    check(s->want && !s->sharpness && !s->request, "nothing of the last game's page is left");
    at = 0;
    page_end();
    return;
  }
  if (is("page-last")) {
    check(page_set("sharpness", 90) && page_set("on", 0), "asked as the game closes");
    at = 0;
    page_end();
    return;
  }
  if (part && t - at < 6000)
    return;
  switch (part) {
  case 0:
    check(page_says("QSSR is on") && page_says("\"on\":1"), "the page says it is on");
    check(page_set("on", 0) && page_set("sharpness", 70), "off, and sharper, at once");
    check(page_says("\"waits\":1") && page_says("\"on\":0"), "on its way");
    break;
  case 1:
    check(!s->want && !s->drawing && s->sharpness == 7 && told("QSSR off"), "both are done");
    check(page_says("\"waits\":0") && page_says("QSSR is off"), "and the page says so");
    check(in_the_file("qssr=off sharpness=70"), "and both are saved");
    frames = s->frames;
    check(page_set("on", 1), "on again");
    break;
  case 2:
    check(s->want && s->drawing && s->frames > frames && !s->refused, "QSSR draws again");
    check(!page_says("\"rate\":-1"), "and its rate is known");
    check(page_set("on", 0), "off by the page and the button in the same moment");
    buttons = L3_LEFT;
    break;
  case 3:
    buttons = 0;
    break;
  case 4:
    check(in_the_file(s->want ? "qssr=on" : "qssr=off") &&
              page_says(s->want ? "\"on\":1" : "\"on\":0") && page_says("\"waits\":0"),
          "game, page and file agree");
    check(page_set("on", 1) && page_set("on", 0) && page_set("on", 1), "a nervous finger");
    break;
  case 5:
    check(s->want && s->drawing && in_the_file("qssr=on"), "the last word counts");
    if (g->sizes[1])
      check(page_set("size", g->sizes[1]), "another size");
    check(page_set("buttons", 0), "and no buttons");
    break;
  case 6:
    if (g->sizes[1])
      check(s->height == g->sizes[1] && in_the_file("size="), "it draws at it");
    check(s->no_buttons && in_the_file("buttons=off") && page_says("\"buttons\":0"),
          "they are off");
    presses = s->presses, buttons = L3_LEFT;
    break;
  case 7:
    check(s->presses == presses && s->want && !s->held_by, "a press does nothing");
    check(pad_seen & 0x80, "and the game sees it");
    buttons = 0;
    check(page_set("buttons", 1), "back on");
    break;
  case 8:
    buttons = L3_LEFT;
    break;
  case 9:
    check(s->presses == presses + 1 && !s->want && !(pad_seen & 0x80), "they work again");
    buttons = 0;
    check(page_set("on", 1), "and QSSR on");
    break;
  default:
    check(s->want && s->drawing, "it is on");
    check(!s->refused, "no picture refused");
    page_end();
    return;
  }
  part++, at = t;
}
void web_wait(int ms) {
  if (is_page())
    page();
  sleep_ms(ms);
}
const char *log_shown(int back) {
  return back ? 0 : last_told[0] ? last_told : 0;
}
enum { NOTES = 16, NOTE_TEXT = 192 };
static char notes[NOTES][NOTE_TEXT];
static unsigned nnotes;
void log_note(const char *format, ...) {
  char line[NOTE_TEXT];
  va_list a;
  va_start(a, format);
  vsnprintf(line, sizeof line, format, a);
  va_end(a);
  say("%s", line);
  memcpy(notes[nnotes++ % NOTES], line, strlen(line) + 1);
}
const char *log_note_line(int back) {
  return back >= 0 && back < NOTES && (unsigned)back < nnotes
             ? notes[(nnotes - 1 - (unsigned)back) % NOTES]
             : 0;
}
void log_note_reset(void) {
  nnotes = 0;
}

/* The size button: each of the game's sizes in turn and round again, then the second one, which the
 * next start has ("kept-size"). "quick-sizes": GTA 6 makes its images between two pictures.
 * "many-sizes": it stops after its last change. "to-stock", "kept-stock": it is left at the game's
 * own size, and starts there. "wobble": a thumb that slips is one press. */
static int is_sizes(void) {
  return is("sizes") || is("kept-size") || is("many-sizes") || is("quick-sizes") ||
         is("to-stock") || is("kept-stock") || is("wobble");
}
/* the textures are as much sharper as the picture is smaller */
static int has_bias(uint32_t lines) {
  float is;
  memcpy(&is, program + GTA6_UPSCALER + 0xb0, 4);
  float to = lines == 1440 ? 0 : lines == 1080 ? -1 : lines == 900 ? -1.263f : -1.585f;
  return is - to < .001f && to - is < .001f;
}
/* 1: done */
static int stock_or_wobble(uint64_t ms) {
  static const uint32_t slips[] = {0x22, 0x62, 0x22, 0x22, 0};
  const qb_state *s = state();
  if (is("wobble")) {
    buttons = ms < 2000 ? slips[ms / 400 < 4 ? ms / 400 : 4] : 0;
    if (ms < 8000)
      return 0;
    check(s->size_presses == 1 && s->height == g->sizes[1], "a slipping thumb is one press");
    return 1;
  }
  if (is("to-stock"))
    buttons = ms < 1200 && ms % 400 < 200 ? 0x22 : 0;
  if (ms < 130000)
    return 0;
  check(s->height == 1440 && gta_out_h == 1440 && !s->drawing && has_bias(1440) &&
            s->size_changes == 1,
        "the game's own size, in one change");
  check(!told("still waiting"), "and QSSR is not waited for");
  int on = 0;
  for (const char *at = all_told; (at = strstr(at, "QSSR ON")); at++)
    on++;
  check(on == is("to-stock"), "it is said to be on only when it was");
  return 1;
}
static void sizes(uint64_t t) {
  static uint64_t at;
  static uint32_t frames, later;
  static int presses, down;
  const qb_state *s = state();
  if (!loaded || s->step != QB_READY || (!is("kept-stock") && !told("QSSR ON")))
    return;
  if (!at)
    at = t, frames = s->frames;
  if (is("to-stock") || is("kept-stock") || is("wobble")) {
    if (stock_or_wobble(t - at)) {
      own_change_done = 1, at = 0;
      close_game();
    }
    return;
  }
  if (is("many-sizes")) {
    if (t - at < (down ? 400 : 4000))
      return;
    at = t, down = !down, buttons = down ? 0x22 : 0;
    if (!down || ++presses < 16)
      return;
    printf("     %u changes\n", s->size_changes);
    check(s->size_changes == GTA6_MOST_CHANGES, "no more changes than allowed");
    check(told("can't change its size any more"), "and the player is told");
    check(s->want && !s->refused, "QSSR stays on");
    own_change_done = 1, at = 0, buttons = 0;
    close_game();
    return;
  }
  if (buttons && t - at > 500)
    buttons = 0;
  if (t - at < 4000)
    later = s->frames;
  if (t - at < 8000)
    return;
  uint32_t n = is("kept-size") ? 1 : (uint32_t)presses % s->sizes;
  if (g->sizes[n] == g->stock_size)
    check(s->height == g->sizes[n] && s->frames == later && gta_out_h == gta_h &&
              told("without QSSR"),
          "the game as it is, and no picture is QSSR's");
  else
    check(s->height == g->sizes[n] && !s->refused && s->frames > frames + 10,
          is("kept-size") ? "the size chosen the last time" : "QSSR draws from the size chosen");
  if (is_gta)
    check(has_bias(g->sizes[n]), "its textures fit the size"),
        check(!odd_layers, "and its extra layer");
  if (is("kept-size") || presses == (int)s->sizes + 1) {
    own_change_done = 1, at = 0, presses = 0;
    close_game();
    return;
  }
  presses++, at = t, frames = s->frames, buttons = 0x22;
}

/* the sharpness buttons: up past the end, down past the other, up to 30 %; the next game of a chain
 * has it still if it is the same one ("kept"), and none if it is another ("not-kept").
 * "no-buttons": the page switches the buttons off, and "still-none" the next time they are */
static int is_sharpness(void) {
  return is("sharpness") || is("kept") || is("not-kept") || is("left-off") || is("stays-off") ||
         is("no-buttons") || is("still-none");
}
static void sharpness(uint64_t t) {
  static const struct {
    int button, times;
    uint32_t is;
    const char *what, *says;
  } parts[] = {{2 | 0x10, 12, 10, "sharper, up to 100 %", "sharpness 100 %"},
               {2 | 0x40, 12, 0, "softer, down to none", "sharpness off"},
               {2 | 0x10, 3, 3, "sharper again, 30 %", "sharpness 30 %"}};
  static int part, press;
  static uint64_t at;
  static uint32_t frames, refused;
  const qb_state *s = state();
  static uint64_t off_at;
  if (is("stays-off") && loaded && s->step == QB_READY) { /* off by the button the last time */
    off_at = off_at ? off_at : t;
    if (t - off_at < 5000)
      return;
    off_at = 0;
    check(!s->want && !s->frames && told("QSSR is off"), "off the last time: it starts off");
    close_game();
    return;
  }
  if (!loaded || s->step != QB_READY || s->frames < 20 || !told("QSSR ON"))
    return;
  if (is("left-off")) {
    off_at = off_at ? off_at : t;
    buttons = t - off_at < 500 ? L3_LEFT : 0;
    if (t - off_at < 5000)
      return;
    off_at = 0;
    check(!s->want && told("QSSR off"), "the button switches it off");
    close_game();
    return;
  }
  if (is("no-buttons")) {
    if (!off_at) {
      off_at = t;
      check(page_set("buttons", 0), "no more buttons");
    }
    if (t - off_at < 2000)
      return;
    off_at = 0;
    check(s->no_buttons && in_the_file("buttons=off"), "off and saved");
    close_game();
    return;
  }
  if (is("still-none")) {
    static uint32_t presses;
    if (!off_at)
      off_at = t, presses = s->presses;
    buttons = t - off_at < 500 ? L3_LEFT : 0;
    if (t - off_at < 3000)
      return;
    off_at = 0;
    check(s->no_buttons && s->presses == presses && s->want, "the buttons are still off");
    check(told("ready") && !told("L3"), "and no message names them");
    close_game();
    return;
  }
  if (!is("sharpness")) {
    check(s->sharpness == (is("kept") ? 3 : 0), "each game keeps the player's own sharpness");
    check(s->frames >= 20 && !s->refused, "and QSSR draws with it");
    close_game();
    return;
  }
  if (!at) {
    check(s->sharpness == 0, "none at the start");
    at = t, frames = s->frames, refused = s->refused;
  }
  if (part == 3 || t - at < 600)
    return;
  at = t;
  if (press < 2 * parts[part].times) { /* down, up, down, up */
    buttons = press++ % 2 ? 0 : parts[part].button;
    return;
  }
  if (press++ < 2 * parts[part].times + 6) /* the payload looks, some pictures are made */
    return;
  check(s->sharpness == parts[part].is && told(parts[part].says), parts[part].what);
  check(s->want && s->frames > frames && s->refused == refused, "QSSR draws, no picture refused");
  frames = s->frames, press = 0;
  if (++part < 3)
    return;
  part = 0, at = 0, own_change_done = 1;
  close_game();
}

static int writes_before; /* in the games that ran earlier */
static uint32_t frames_when_off;
static uint64_t started, on_at;
/* a chain: the games still to come */
static char *games_left;
static void next_of_chain(void) {
  static char how[32];
  char *one = strsep(&games_left, ","), *colon = strchr(one, ':');
  snprintf(how, sizeof how, "%s", colon ? colon + 1 : "accepted");
  if (colon)
    *colon = 0;
  scenario = how;
  choose(one);
}
static void next_game(void) {
  running = 0;
  for (int i = 0; i < 2; i++)
    pthread_join(loops[i], 0);
  if (is_gta && !is("other-version")) /* that one is not the payload's doing */
    kept_size = program[0xc7a3e1 + 3], memcpy(kept_scales, program + GTA6_SCALES_AT, 18);
  opened = loaded = mounted = was_shown = 0;
  writes_before = writes;
  program = 0; /* made anew */
  protection = 3;
  f = r = 0, started = 0, refused_is_open = 0;
  all_told[0] = 0;
  next_of_chain();
}
/* called at every wait of the payload */
static void act(void) {
  static int step;
  uint64_t t = now_ms();
  if (!started)
    started = t;
  if (refused_is_open) {
    if (t - started > 3000)
      next_game();
    return;
  }
  if (t - started > (is("no-shaders")                                 ? 1500000
                     : is("all")                                      ? 400000
                     : is("random") || sb_scenario() || pg_scenario() ? 900000
                                                                      : 200000))
    close_game();
  if (is_sizes()) {
    sizes(t);
    return;
  }
  if (is_sharpness()) {
    sharpness(t);
    return;
  }
  if (is_page())
    return;
  if (is_odd_order()) {
    odd_order(t);
    return;
  }
  if (is_own_change()) {
    own_change(t);
    return;
  }
  if (sb_scenario() || (is_sb && is("random"))) {
    if (loaded && running)
      sb_scenario() ? sb_follow(sb_scenario(), t) : sb_random(t);
    return;
  }
  if (pg_scenario() || (is_pg && (is("random") || is("no-shaders")))) {
    if (loaded && running)
      pg_scenario()      ? pg_follow(pg_scenario(), t)
      : is("no-shaders") ? pg_no_picture(t)
                         : pg_random(t);
    return;
  }
  if (is("trip") && loaded && state()->frames > 50)
    spoil = 1;
  if (is("trip") && told("refused several"))
    close_game();
  if (!is("all") && !is("crash") && !is("trip") && session_stage == QB_STAGE_ALL && loaded &&
      state()->frames > 50)
    close_game(); /* it worked: no need to look longer */
  if (is("crash") && loaded && state()->frames > 5)
    crashed = 1, running = 0;
  if (is("closed-early") || !loaded || !is("all"))
    return;
  if (step == 0 && told("QSSR ON"))
    step = 1, on_at = t, unexpected_at_start = console_missing_calls + console_submits;
  if (step == 1 && t - on_at > 12000)
    step = 2, on_at = t, buttons = L3_LEFT;
  if (step == 2 && t - on_at > 1000)
    step = 3, on_at = t, buttons = 0, frames_when_off = 0;
  if (step == 3 && t - on_at > 5000)
    frames_when_off = frames_when_off ? frames_when_off : state()->frames;
  if (step == 3 && t - on_at > 12000) {
    check(told("QSSR off"), "the button switches it off");
    check(is_gta || is_sb || is_pg || meddled,
          "the game set its own size while QSSR was about to go on");
    if (is_sh2)
      check(settings_are_back(), "the game has its own settings back");
    else if (is_sb)
      check(sb_is_back() && sb_get(&sb, S_FSR2) == 1, "the game has FSR 2 and its settings back");
    else if (is_pg)
      check(pg_is_back(), "the game has FSR 1 and its quality back");
    else if (!is_gta)
      check(is_drawn(50) && has_blocks(1), "the game has its own size and 2x2 blocks back");
    check(state()->frames == frames_when_off, "and then no frame is QSSR's");
    second_thought = !is_gta && !is_sb && !is_pg;
    step = 4, on_at = t, buttons = L3_LEFT, all_told[0] = 0;
  }
  if (step == 4 && t - on_at > 1000) {
    buttons = 0;
    if (second_thought && t - on_at < 6000)
      return;
    if (second_thought) {
      check(second_thought == 2 && state()->frames == frames_when_off,
            "a second thought: it stays off");
      check(is_sh2 ? settings_are_back() : is_drawn(50) && has_blocks(1),
            "and the game's size is back");
      second_thought = 0;
      on_at = t, buttons = L3_LEFT;
      return;
    }
    step = 5, on_at = t;
  }
  if (step == 5 && t - on_at > 12000) {
    check(told("QSSR ON"), "pressed again: on again");
    if (is_sb)
      check(sb_draws(), "and draws at 1920x1080");
    if (is_pg)
      check(pg_draws() && pg_has_stock_code(), "and draws at its size; the game's code is back");
    if (!is_sh2 && !is_gta && !is_sb && !is_pg)
      check(is_drawn(40) && has_blocks(0), "and the game may draw smaller, without 2x2 blocks");
    if (is_sh2)
      check(sh2_settings[SH2_SCREEN_PERCENTAGE].value == 50, "and draws at half size");
    if (is_sh2)
      check(sh2_settings[SH2_DYNAMIC_RESOLUTION].value == 2 &&
                sh2_settings[SH2_LARGEST].value == 50,
            "at most, and the game still varies it");
    uint64_t v = stock_value(&g->hooks[0]); /* the system links the game's imports again */
    memcpy(program + g->hooks[0].off, &v, 8);
    step = 6, on_at = t;
  }
  if (step == 6 && t - on_at > 5000) {
    uint64_t v;
    memcpy(&v, program + g->hooks[0].off, 8);
    check(v == (uint64_t)con.qssr + g->hooks[0].agent_off, "a hook the system took out is back");
    if (is_gta) {
      layer = 0;
      step = 9, on_at = t;
      return;
    }
    if (is_sh2 || is_sb || is_pg) {
      running = 0;
      return;
    }
    drawn[0].values[0] = drawn[0].values[1] = 75; /* the player picks Graphics mode, */
    blocks.values[0] = blocks.values[1] = 1;
    step = 7, on_at = t;
  }
  if (step == 9 && t - on_at > 5000) {
    check(state()->drawing, "without the extra layer QSSR goes on");
    check(strstr(logged_effect, "layer 0") && effects_logged == 2, "which is logged once");
    void (*scales)(void *);
    set_scales(0);
    memcpy(&scales, program + GTA6_UPSCALER_VT_SCALES, 8);
    scales(program + GTA6_UPSCALER);
    check(*(uint64_t *)(program + GTA6_SCALES) == 0x3f8000003f000000 && has_stock_scales() &&
              program[0xc7a3e1 + 3] == 0x85 - GTA6_POOL_LESS / 16,
          "1080p by our hook, the game's code is back, its pool is smaller");
    check(!haze[0x3000] && !memcmp(haze, haze + 1, 0xffff), "the haze's old data is gone");
    running = 0;
  }
  if (step == 7 && t - on_at > 2000) {
    check(is_drawn(40) && has_blocks(0), "another mode's size and blocks are changed too");
    check(drawn[1].values[0] == 50, "and it draws no more than QSSR takes");
    drawn[1].values[0] = drawn[1].values[1] = 100; /* which is set in two steps */
    step = 8, on_at = t;
  }
  if (step == 8 && t - on_at > 2000) {
    check(drawn[0].values[0] == 75 && drawn[0].flags == 0x0a000020,
          "but not in a mode too large for QSSR: the game has its own back");
    check(has_blocks(0), "and that mode keeps having no 2x2 blocks");
    running = 0;
  }
}

/* how many of the hooks lead to us; -1 = something else is in one */
static int hooked(void) {
  int n = 0;
  for (int i = 0; i < g->nhooks; i++) {
    uint64_t v;
    memcpy(&v, program + g->hooks[i].off, 8);
    if (v == (uint64_t)con.qssr + g->hooks[i].agent_off)
      n++;
    else if (v != stock_value(&g->hooks[i]))
      return -1;
  }
  return n;
}
static int goes_on(void) {
  if (!running)
    return went_on;
  long f = game_frames, r = game_reads;
  usleep(100000);
  return game_frames > f && game_reads > r;
}

static int is_starter(uint64_t at) {
  return at >= (uint64_t)program + g->spare_off &&
         at < (uint64_t)program + g->spare_off + QB_SPARE_LEN;
}
static void check_order(void) {
  uint64_t pad = (uint64_t)program + g->hooks[g->nhooks - 1].off;
  int first_hook = 0, last_starter = 0, pads = 0;
  for (int i = 0; i < writes && i < 4096; i++) {
    int is_hook = 0;
    for (int k = 0; k < g->nhooks - 1; k++)
      is_hook |= order[i] == (uint64_t)program + g->hooks[k].off;
    if (is_hook && !first_hook)
      first_hook = i;
    if (is_starter(order[i]))
      last_starter = i;
    pads += order[i] == pad && (!first_hook || i == first_hook + g->nhooks - 1);
  }
  check(first_hook > last_starter, "our threads are done before the hooks go in");
  check(pads == 3, "the controller read: in and out for the starter, then the last hook");
}

/* one session of the payload after another, as main.c does it */
static _Noreturn void run_chain(void) {
  for (;;) {
    if (!setjmp(out))
      session_run();
    int accepted = is("accepted") || is_sharpness() || is_sizes() || is_page(),
        off = is("stays-off") ||
              is("kept-stock"); /* not before: a refused game may have closed only now */
    check(!looked_while_refused, "a refused game is not looked at again");
    check(left_with == 0 && marker_look() == MARKER_NONE, "a clean end");
    if (accepted) {
      check(off || (told("QSSR ON") && state()->frames >= 20), "it had QSSR");
      check(told("closed. Ready") && !state()->refused, "and ended well");
      check(hooked() == g->nhooks, "all its hooks were in");
    } else {
      static const qb_game *was_unsuited;
      check(!loaded && hooked() <= 0 && (is("closed-in-check") || goes_on()),
            "it was refused and goes on");
      if (was_unsuited == g)
        check(writes == writes_before, "after a start in vain the next one is left as it is");
      if (is("now-suits"))
        check(told("has what QSSR needs now"), "a newer library in the game is noticed");
      was_unsuited = is("old-graphics") ? g : 0;
    }
    if (is_gta && base_runs)
      check(!not_one_upscaler, "one upscaler for each picture");
    check(!sh2_wrong && !sb_wrong && !pg_wrong, "the pretend game had nothing to complain about");
    if (!games_left || bad)
      break;
    if (accepted || is("closed-in-check"))
      next_game();
    else
      started = 0, refused_is_open = 1; /* act() closes it and opens the next */
  }
  marker_clear();
  _exit(bad);
}

int main(int argc, char **argv) {
  setvbuf(stdout, 0, _IOLBF, 0);
  libraries = argv[1];
  scenario = argv[3];
  if (is("chain"))
    games_left = argv[2], next_of_chain();
  else
    choose(argv[2]);
  is_other_region = argc > 4 && !strcmp(argv[4], "other-region");
  is_original = argc > 4 && !strcmp(argv[4], "original");
  number = argc > 4 ? atoi(argv[4]) : 0;
  static char other[1024];
  if (argc > 4 && !strcmp(argv[4], "other-library")) {
    snprintf(other, sizeof other, "%s/backport/libSceAgc.sprx", libraries);
    console_other_agc = other;
  }
  if (is("stage"))
    session_stage = number;
  if (is("fail-once"))
    fail_from = fail_to = number;
  if (is("fail-on"))
    fail_from = number, fail_to = 1 << 30;
  if (is("no-memory"))
    console_free_memory = 40 << 20;
  marker_boot = 1;
  marker_clear();
  if (games_left || is("accepted"))
    run_chain();
  if (!setjmp(out))
    session_run();
  int hooks = hooked(), marker = marker_look() != MARKER_NONE;

  if (is("all")) {
    check(left_with == 0 && !marker, "a clean end when the game is closed");
    check(state()->frames > 100 && !state()->refused, "QSSR makes frames, none refused");
    check(hooks == g->nhooks, "all hooks were in");
    check(console_missing_calls + console_submits == unexpected_at_start,
          "frames call and send nothing by themselves");
    check_order();
    char path[64];
    snprintf(path, sizeof path, "./games/%s/" COPY_NAME, g->title);
    check(!access(path, R_OK), "the library's copy was made");
    printf("     %d writes, %u frames\n", writes, state()->frames);
  } else if (is("second-agc")) {
    check(left_with == 0 && !marker && hooks == g->nhooks, "a second AGC version is no obstacle");
    check(state()->frames > 100 && !state()->refused, "QSSR makes frames all the same");
  } else if (is("new-firmware")) {
    check(waited_for_firmware == 1, "the firmware is looked at first, once");
    check(loaded && hooks == g->nhooks && state()->step == QB_READY, "then QSSR gets in");
    check(told("is new to QSSR Bridge") && told("QSSR ON"), "and we ask how it looks");
    check(left_with == 0 && !marker, "a clean end");
  } else if (is("stage")) {
    int in = number >= 4 || (number >= 2 && g->setup_off == 0);
    check(left_with == 0 && !marker, "a clean end");
    check(hooks == (in ? g->nhooks : 0), "the hooks this stage should have");
    if (number >= 2)
      check(state()->step == (number == 2   ? QB_NEW
                              : number == 3 ? QB_QSSR_READY
                                            : QB_READY),
            "the step this stage should reach");
    if (number >= 2 && number < 5)
      check(!state()->frames && !state()->want, "no frame is QSSR's");
  } else if (is("fail-once") || is("fail-on") || is("closed-early")) {
    int safe = hooks == 0 || (hooks == g->nhooks && !told("could not be put back"));
    check(safe || told("close"), "all hooks or none, or the user is told to close the game");
    check(left_with == 0 || told("close it") || told("close the game") || told("closed"),
          "a message says what to do");
    check(left_with != 0 || !marker, "the marker fits the end");
    if (is("closed-early"))
      check(left_with == 0 && told("was closed"), "a normal close is seen as one");
    else
      check(goes_on(), "the game goes on");
    printf("     end %d, hooks %d: %s\n", left_with, hooks, last_told);
  } else if (is("trip")) {
    /* the game hears of it at its next controller read: a few more pictures may come before */
    check(told("refused several") && state()->refused >= 3 && state()->refused < 8,
          "three bad frames switch it off");
    check(is_gta || (!setting[0] && own_pictures && (!is_sh2 || settings_are_back())),
          "the game makes its own picture again");
    check(!is_gta || state()->images[0][6] == 2u << 20, "the log has the image it refused");
    check(goes_on(), "the game goes on");
    check(!is_sb || (usleep(300000), sb_is_back()), "with its own settings");
    check(!is_pg || (usleep(300000), pg_is_back()), "with its own upscaler");
  } else if (is_pg && (is("cached") || is("late-cached") || is("late"))) {
    int late = !is("cached");
    check(left_with == 0 && !marker && pg_has_stock_code(), "the game's code is its own again");
    check(late ? told("too late") && !loaded : state()->frames > 50 && told("QSSR ON"),
          late ? "too late: the user is asked to open it again" : "our code from before is known");
    check(writes == (is("late") ? 0 : 1) || !late, "nothing else is touched");
    check(late ? goes_on() : 1, "the game goes on");
  } else if (pg_scenario() || (is_pg && is("no-shaders")) || sb_scenario() ||
             ((is_sb || is_pg) && is("random"))) {
    check(own_change_done, "QSSR was on, and all of it was tried");
    check(left_with == 0 && !marker, "a clean end");
    check(goes_on(), "the game goes on");
  } else if (is_own_change() || is_odd_order() || is_sharpness() || is_sizes() || is_page()) {
    check(own_change_done, "QSSR was on, and the change was tried");
    check(left_with == 0 && !marker, "a clean end");
    check(goes_on(), "the game goes on");
  } else if (is("cached")) {
    /* the console kept the game's code as an older payload had changed it */
    check(left_with == 0 && state()->frames > 50 && told("QSSR ON"), "an older pool size is known");
    check(program[0xc7a3e1 + 3] == 0x85 - GTA6_POOL_LESS / 16, "and gets our value");
    check(told_cached && has_stock_scales(), "1080p from the file cache is logged and tidied up");
  } else if (is("rollback") || is("late-cached") || is("late-scales")) {
    check(left_with == 0 && !marker && told("too late"), "the user is asked to open it again");
    check(has_stock_scales(), "the game's scales are its own");
    check(writes == (is("rollback") ? 12 : is("late-cached") ? 1 : 0), "nothing else is touched");
    check(goes_on(), "the game goes on");
  } else if (is("flaky") || is("changing-look")) {
    check(left_with == 0 && state()->frames > 50 && told("QSSR ON"), "works all the same");
    check(!told("too little stack"), "no false alarm");
  } else if (is("blind")) {
    check(left_with == 2 && marker && !mounted, "stopped, marked, the folder is gone");
  } else if (is("left-mount")) {
    check(left_with == 2 && marker && told("restart the console"), "told to restart the console");
  } else if (is("crash")) {
    check(left_with == 2 && marker && told("CRASHED"), "a crash is told and marked");
  } else if (is("small-stack") || is("no-memory")) {
    check(is_gta || is("no-memory") ? !state()->frames : state()->frames > 0, "no frame if unsafe");
    check(goes_on(), "the game goes on");
    printf("     end %d: %s\n", left_with, all_told);
  } else if (is("no-thread") || is("no-controller")) {
    check(left_with == 0 && !marker && !hooks && !loaded, "nothing got in: as if refused");
    check(told("did not get into the game and stays off"), "the user is told how to try again");
    check(!is_gta || (has_stock_scales() && told("open it again")), "no 1080p without QSSR");
    check(goes_on(), "the game goes on");
  } else if (is("slow-thread")) {
    check(left_with == 2 && marker && !hooks && told("close"), "half started: stopped and marked");
  } else if (is("no-mount") || is("refused-library") || is("stuck-load")) {
    check(left_with == 2 && marker && !hooks && told("close"), "stopped, marked, told to close");
    check(goes_on(), "the game goes on");
  } else { /* refusals before anything is changed */
    /* GTA 6 was prepared already: ten times the pool, the scales and those back again */
    int prepared = is_gta && !is("late") && !is("other-version") && !is("new-version");
    int before = prepared ? 12 : is_pg && !is("late") ? 2 : 0; /* Pragmata: 18 bytes, and back */
    check(left_with == 0 && !marker && writes == before,
          before ? "refused: only its smaller pool stays" : "refused, nothing changed");
    check(!is_pg || pg_has_stock_code(), "the game's code is its own");
    check(!is_gta || has_stock_scales(), "no 1080p without QSSR");
    check(!prepared || told("open it again"), "the user is told to open it again");
    check(goes_on(), "the game goes on");
    int looked = new_version_report()[0] != 0;
    /* A changed hook or code check also requests a report, even at the usual import count.
     * GTA's other-version fixture instead fails before the hook checks, at its pool budget. */
    int failed_check = is("other-code") || is("other-mod") || (is("other-version") && !is_gta);
    int expect_report = g->marks && (is("new-version") || is("other-imports") || failed_check);
    check(looked == expect_report && !!told("Please send the report") == looked,
          looked ? "a new version was looked at" : "no look: it is not a new version");
    printf("     %s\n", last_told);
  }
  if (is_gta && base_runs)
    check(!not_one_upscaler, "one upscaler for each picture, and the game's books are right");
  if (is_sh2)
    check(!sh2_wrong, "the pretend game had nothing to complain about");
  if (is_sb) {
    check(!sb_wrong, "the pretend game had nothing to complain about");
    if (is("film"))
      check(sb_film_fsr2 > 2, "in a film without pictures QSSR does not wait for ever");
    if (is("break-in-leaving"))
      check(!sb_break_in_leaving, "the game broke in while QSSR left");
    const sb_state *s = (const sb_state *)state();
    check(!loaded || !s->pssr.on || s->pssr.other_threads, "another thread's reads are left alone");
    printf("     %ld pictures by FSR 2, %ld by neither; it said Pro in %d\n", sb_by_fsr2,
           sb_neither, sb_says_pro);
  }
  if (is_pg) {
    check(!pg_wrong, "the pretend game had nothing to complain about");
    if (is("all")) {
      check(pg_budget_is(0), "the game's own code hands all of its memory on");
      memcpy(program + PG_BUDGET_AT, (uint8_t[])PG_BUDGET_OURS, 18);
      check(pg_budget_is(64 << 20) && !pg_wrong, "and ours 64 MB less, whatever the size");
    }
    printf("     %ld pictures by FSR 1, %ld by PSSR, %ld by nobody\n", pg_by_fsr1, pg_by_pssr,
           pg_by_nobody);
  }
  marker_clear();
  _exit(bad);
}
