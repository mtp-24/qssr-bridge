/* The commands our agents record must be the very ones the library records when it is called
 * directly with the values worked out by hand here. Each mode is one process, so that addresses are
 * the same. usage: frames <libraries> <gta6|ff7r|sh2|sh2-107|stellar|pragmata> <agent|direct> <out>
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "sh2_game.h"
#include "stellar_game.h"
#include "pragmata_game.h"
#include "../../core/qssr_library.h"
#include "../../games/ff7_rebirth/agent.h"
#include "../../games/gta6/agent.h"
#undef qb
#include "../../payload/agc.h"
#include "../../payload/game.h"
#include "../../payload/thread.h"

/* the player's sizes in GTA 6, one after the other through its scenes */
static const uint32_t gta_drawn[3][2] = {{1920, 1080}, {1600, 900}, {1280, 720}};

extern const qb_game qb_game_ff7_rebirth, qb_game_gta6;
/* what the pretend game writes before ours: one word for each group of waits */
enum { GAME_WORDS = 2 };
static console con;
static FILE *out;

void say(const char *f, ...) {
  (void)f;
}
void tell(const char *f, ...) {
  (void)f;
}
static int here_read(uint64_t at, void *to, size_t n) {
  memcpy(to, (void *)at, n);
  return 0;
}
static const qb_memory here = {here_read, 0};
static int no_pad(int handle, void *data) {
  (void)handle, (void)data;
  return 0;
}

typedef struct {
  float jx, jy;
  int reset;
} gta_scene;
static const gta_scene gta_scenes[] = {
    {.25f, -.25f, 1}, {-.125f, .375f, 0}, {.5f, .5f, 0}, {0, 0, 1}, {-.5f, .1f, 0}};

static void keep(const uint32_t *at) {
  fwrite(at, 4, QSSR_FRAME_WORDS, out);
}
static void stop(const char *why) {
  printf("FAIL frames: %s\n", why);
  exit(1);
}

/* ---- through our agent ---- */

static uint32_t agent_offset(const qb_game *g, int hook) {
  return g->hooks[hook].agent_off;
}

static qb_state *fill(uint8_t *game_at, uint32_t len) {
  qb_state *s = (void *)(con.qssr + QSSR_STATE);
  *(void **)(con.qssr + QSSR_STATE_SLOT) = s;
  s->version = QB_STATE_VERSION;
  s->len = len;
  s->game = game_at;
  s->agc = con.agc;
  const char *why = agc_find(&here, (uint64_t)con.agc, con.agc_init, &s->agc_places);
  if (why)
    printf("FAIL %s\n", why), exit(1);
  s->direct_memory = con.direct_memory;
  s->allocate = console_allocate;
  s->query = console_query;
  s->available = console_available;
  s->pad_read = no_pad;
  s->thread = thread_pointer();
  s->start_on = 1;
  return s;
}

static void must(int good, const char *what) {
  if (!good)
    stop(what);
  printf("ok   gta6: %s\n", what);
}

static const qssr_size gta_size = GTA6_QSSR_SIZE;

static int count(int kind) {
  int n = 0;
  for (int i = 0; i < ncalls; i++)
    n += calls[i].kind == kind;
  return n;
}
static int first(int kind) {
  for (int i = 0; i < ncalls; i++)
    if (calls[i].kind == kind)
      return i;
  return -1;
}
/* the kinds of calls after the last wait, in order, each as one letter */
static const char *layer_calls(void) {
  static char text[64];
  int n = 0, from = 0;
  for (int i = 0; i < ncalls; i++)
    if (calls[i].kind == 3)
      from = i + 1;
  for (int i = from; i < ncalls && n < 63; i++)
    text[n++] = calls[i].kind == 1   ? 't'
                : calls[i].kind == 5 ? 'x'
                : calls[i].kind == 6 ? 'c'
                                     : (char)('A' + calls[i].kind - L_NUMBERS);
  text[n] = 0;
  return text;
}
static int all_right(int kind) {
  for (int i = 0; i < ncalls; i++)
    if (calls[i].kind == kind && !calls[i].b)
      return 0;
  return count(kind) > 0;
}

/* After QSSR the game must think that nothing is bound: the first, some middle and the last of what
 * the Pro's path writes, and what lies next to it. Without a layer nothing writes there later. */
static int all_forgotten(void) {
  uint32_t next = 0x24 * 2654435761u; /* what gta6_frame filled in */
  return *(uint32_t *)(ctx + 0x20) == ~0u && ctx[0x24] == 0xff &&
         ctx[0x25] == (uint8_t)(next >> 8) && !*(uint64_t *)(ctx + 0x18) &&
         !*(uint32_t *)(ctx + 0x12568) && *(uint16_t *)(ctx + 0x12298) == 0x1ff &&
         *(uint16_t *)(ctx + 0x1229a) == 0x100 && *(uint32_t *)(ctx + 0x12230) == 0x34000000 &&
         *(uint32_t *)(ctx + 0x125cc) == 0x34000000 &&
         *(uint64_t *)(ctx + 0x123b0) == 0x3fffffdffffull &&
         *(uint64_t *)(ctx + 0x123b8) == 0x3720002f0ffull && !*(uint32_t *)(ctx + 0x1e748) &&
         *(uint32_t *)(ctx + 0x12250) == ~*(uint32_t *)(ctx + 0x121e0) &&
         *(uint64_t *)(ctx + 0x49050) == ~0ull && !ctx[0x49067];
}

/* The game's extra layer after QSSR, step by step as on a Pro. */
static void gta_layer(gta6_state *s, void *(*make)(void *, void *, void *)) {
  uint8_t *u = program + GTA6_UPSCALER;
  static uint8_t before[CTX_SIZE];
  uint32_t frames = s->common.frames;
  long ran = base_runs;
  s->last_bits[0] = 2, s->last_bits[1] = 0;
  gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
  *(uint32_t *)(ctx + 0x123c0) = 5;
  ncalls = 0;
  make(result, u, inputs);
  must(s->common.frames == frames + 1 && base_runs == ran, "with the extra layer QSSR draws");
  /* numbers, bind, make, two reads, targets, depth, technique, draw, keep */
  must(!strcmp(layer_calls(), "ABCDtFtFGHIJEDttc"), "enlarged: the Pro's steps in the Pro's order");
  int n = first(L_STEP), m = ncalls - 4; /* the last three keep the picture */
  must(calls[n].a == 3 && calls[n].b == (1920ull << 32 | 1080) && calls[m].kind == L_STEP &&
           calls[m].a == 1 && calls[m].b == calls[n].b,
       "made and kept at the drawn size");
  must(calls[first(L_NUMBERS)].a == 0x41 + 5 * 10 && all_right(L_NOTE_NUMBERS) &&
           all_right(L_NOTE_READ) && all_right(L_TARGETS) && all_right(L_DEPTH) &&
           all_right(L_TECHNIQUE) && all_right(L_DRAW),
       "each called as the game calls it");
  must(numbers[0] == 1920 && numbers[1] == 1080 && numbers[2] == 1 / 1920.f && numbers[8] == 3840 &&
           numbers[9] == 2160 && numbers[11] == 1 / 2160.f,
       "its numbers: the sizes");
  const int32_t *whole = (const int32_t *)numbers;
  must(numbers[16] == -.25f && numbers[17] == .125f && whole[18] == 1 && whole[19] == 2 &&
           whole[20] == 1 && numbers[21] == .9f && !whole[22] && whole[23] == 3 && !whole[24] &&
           numbers[36] == .9f,
       "its numbers: the shift, the bits and the game's own");
  must(s->last_bits[0] == 2 && s->last_bits[1] == 1, "the bits are remembered");
  must(targets_seen[0] == textures[HANDED] && targets_seen[1] == textures[HANDED + 1],
       "drawn into the two images the game reads");
  must(drawn_states[0] == 0x21 && drawn_states[1] == 0x2222 && drawn_states[2] == 0x2323 &&
           drawn_states[3] == 4,
       "with the game's ordinary states");
  must(ctx[0x1221c] != 0x21 && ctx[0x1221c] != 0x51 && !*(uint64_t *)(ctx + 0x125d8) &&
           !ctx[0x1222c] && !*(uint32_t *)(ctx + 0x123c0) && !*(uint32_t *)(ctx + 0x122b0),
       "which are put back after the draw");
  must(*(void **)(ctx + 0x40 + 8 * ((0x41 + 0) >> 2)) == views[MADE] &&
           *(void **)(ctx + 0x40 + 8 * ((0x41 + 25) >> 2)) == views[MADE + 1],
       "from the two images the layer was made in");
  /* the same size in and out */
  gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
  memcpy(program + GTA6_DRAWN_SIZE, program + GTA6_OUTPUT_SIZE, 8);
  ncalls = 0;
  make(result, u, inputs);
  must(!strcmp(layer_calls(), "ABCDEDttc"), "not enlarged: no draw is needed");
  must(calls[first(L_STEP)].b == (3840ull << 32 | 2160), "and it is made at the finished size");
  s->common.want = 0;
  ncalls = 0;
  make(result, u, inputs);
  must(!strcmp(layer_calls(), "x") && layer_told, "and the game's own upscaler makes its own");
  s->common.want = 1;
  /* two pictures by the game's upscaler, with our layer: the second one takes from the first */
  s->common.want = 0;
  for (int i = 0; i < 2; i++) {
    gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
    make(result, u, inputs);
  }
  must(numbers[0x54 / 4] == .9f && numbers[0x58 / 4] == .9f,
       "and builds up while the game's own upscaler runs");
  s->common.want = 1;
  /* what the inputs ask for */
  gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
  inputs[0x3e] = 1;
  ncalls = 0;
  make(result, u, inputs);
  must(!strcmp(layer_calls(), "ABCDtFtFGHIJttc") && whole[24] == 1,
       "when the game makes it from the kept one: ours is not kept, but the picture is");
  s->common.want = 0;
  gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
  inputs[0x3e] = 1;
  ncalls = 0;
  make(result, u, inputs);
  must(!strcmp(layer_calls(), "xABCDtFtFGHIJ"), "the same after the game's own upscaler");
  s->common.want = 1;
  gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
  inputs[0x60] = 0;
  ncalls = 0;
  make(result, u, inputs);
  must(!strcmp(layer_calls(), "ttc"), "no layer: no steps");
  must(all_forgotten(), "the game thinks that nothing is bound");
  must(s->last_bits[0] == -1 && s->last_bits[1] == -1, "and the next layer starts afresh");
  gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
  make(result, u, inputs);
  must(whole[19] == 2 && !whole[21] && !whole[22], "with nothing of the kept one");
  gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
  *(uint32_t *)(inputs + 0xa0) = 0x30;
  make(result, u, inputs);
  must(whole[19] == -1 && whole[20] == -1 && !whole[21] && !whole[22], "no bit or several: -1");
  /* something is missing: nothing at all may be recorded before the game's upscaler runs */
  void *const missing[] = {program + GTA6_LAYER + 0x38,
                           program + GTA6_LAYER + 0x48,
                           program + GTA6_LAYER + 0x58,
                           program + GTA6_LAYER + 0x68,
                           program + GTA6_LAYER + 0x10,
                           inputs + 0x68,
                           inputs + 0x70,
                           inputs + 0x80,
                           inputs + 0x88,
                           inputs + 0x98};
  for (unsigned i = 0; i < sizeof missing / sizeof *missing; i++) {
    void *was;
    gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
    memcpy(&was, missing[i], 8), memset(missing[i], 0, 8);
    memcpy(before, ctx, CTX_SIZE);
    ncalls = 0, frames = s->common.frames, ran = base_runs;
    s->common.refused = s->common.streak = 0;
    make(result, u, inputs);
    if (s->common.frames != frames || base_runs != ran + 1 || s->common.refused != 1 ||
        calls[0].kind != 5)
      stop("an incomplete layer was not left to the game");
    if (ncalls == 1 && memcmp(before, ctx, CTX_SIZE))
      stop("a refusal left something behind");
    memcpy(missing[i], &was, 8);
  }
  must(1, "a layer that is not set up is left to the game, with nothing recorded");
  s->common.refused = s->common.streak = 0;
}

/* The game's own upscaler starts the layer afresh when the camera jumps; so must we. */
static void gta_camera_cut(gta6_state *s, void *(*make)(void *, void *, void *)) {
  uint8_t *u = program + GTA6_UPSCALER;
  int seen[3];
  s->common.want = 0;
  *(float *)(u + 0xa4) = .5f;
  *(float *)(u + 0xa0) = 1;
  for (int i = 0; i < 3; i++) {
    gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
    *(float *)(inputs + 0x48) = i ? 9 : 1.25f;
    ncalls = 0;
    make(result, u, inputs);
    seen[i] = count(L_BIND) == 1 && !inputs[0x3d] ? (int)calls[first(L_BIND)].b : -1;
  }
  must(!seen[0] && seen[1] == 1 && !seen[2], "a camera cut with QSSR off: the layer starts afresh");
  s->common.want = 1;
}

/* Images made anew are seen even if the new ones have the old ones' pointers. */
static void gta_remade(gta6_state *s, void *(*make)(void *, void *, void *)) {
  uint8_t *u = program + GTA6_UPSCALER;
  gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
  make(result, u, inputs);
  uint32_t made = s->made, frames;
  s->run = 120;
  gta6_frame(1920, 1080, 3840, 2160, .25f, -.125f);
  frames = s->common.frames;
  images[0][0] ^= 0x100;
  s->last_bits[0] = 2, s->last_bits[1] = 1, numbers[21] = 5;
  make(result, u, inputs);
  must(s->common.frames == frames && s->made == made + 1, "an old pointer, another place: new");
  must(!numbers[21], "the layer takes nothing from the images before");
  images[0][0] ^= 0x100;
  make(result, u, inputs);
  made = s->made;
  program[GTA6_RESETTING] = 1;
  make(result, u, inputs);
  must(s->made == made, "while the game makes them they are not counted");
  program[GTA6_RESETTING] = 0;
  s->last_bits[0] = 2, s->last_bits[1] = 1, numbers[21] = 5;
  make(result, u, inputs);
  must(!numbers[21], "nor from those before, when the new ones are in the same places");
  make(result, u, inputs);
  must(s->made == made + 1, "but once afterwards, even in the same places");
}

/* One picture each way: which upscaler ran, and what the game finds afterwards. */
static void gta_one_upscaler(gta6_state *s, void *(*make)(void *, void *, void *)) {
  uint8_t *(*last)(void *) = (void *)(con.qssr + agent_offset(&qb_game_gta6, 1));
  void (*again)(void *) = (void *)(con.qssr + agent_offset(&qb_game_gta6, 2));
  uint8_t *u = program + GTA6_UPSCALER;
  uint64_t before[6], after[6], *shift = (uint64_t *)(u + 0x1c8);
  float *seen = (float *)(u + 0xa0);
  s->last = (void *)(program + GTA6_LAST);
  s->again = (void *)(program + GTA6_AGAIN);
  for (int second = 0; second < 2; second++) {
    u[0x98] = (uint8_t)second;
    *shift = 21;
    memcpy(before, u + 0x58, 48);
    memset(result, 0xee, sizeof result);
    long ran = base_runs;
    uint32_t frames = s->common.frames;
    gta6_frame(1920, 1080, 3840, 2160, .25f, -.25f);
    must(make(result, u, inputs) == result && s->common.frames == frames + 1 && base_runs == ran,
         second ? "two images: only QSSR runs" : "one image: only QSSR runs");
    memcpy(after, u + 0x58, 48);
    must(!memcmp(after, before + 3 * second, 24) && !memcmp(after + 3, before + 3 - 3 * second, 24),
         "the finished image is where the game's upscaler leaves it");
    must(!memcmp(s->common.images[0], images[after[0] == (uint64_t)textures[4] ? 4 : 0], 32),
         "and QSSR drew into that one");
    must(!memcmp(result, u + 0x58, sizeof result), "the answer is the upscaler's");
    must(*shift == 22 && *(uint32_t *)(u + 0x1b4) == 21 % 8, "the camera's shift moves on by one");
    must(*seen < -1e20f, "the game's upscaler will start afresh");
    must(last(u) == *(uint8_t **)(*(uint8_t **)(after[0] + 8) + 0x28),
         "last frame's picture is the finished image");
    /* a menu: the game asks for the same picture again. Mostly it says before that it will stand
     * still, not always */
    long restored;
    for (int kept = 0; kept < 2; kept++) {
      gta6_frame(1920, 1080, 3840, 2160, .25f, -.25f);
      inputs[0x3e] = (uint8_t)kept;
      u[0x1d0] = (uint8_t)kept, u[0x1d1] = (uint8_t)!kept;
      ncalls = 0;
      make(result, u, inputs);
      int finished = *(uint8_t **)(u + 0x58) == textures[4] ? 4 : 0;
      must(s->common.frames == ++frames + 1 && s->saved && count(6) == 1 &&
               copied_from == finished && copied_to == SAVED + kept && calls[ncalls - 1].kind == 6,
           "QSSR's picture is kept, after everything is drawn");
      restored = again_runs;
      u[0x1d0] ^= 1, u[0x1d1] ^= 1; /* as the game does after a new picture */
      again(u), again(u);
      must(again_runs == restored + 2 && put_back == copied_to && s->not_saved == (uint32_t)second,
           "and the game puts that one back, as often as it likes");
    }
    /* what can't be copied is not */
    for (int odd = 0; odd < 3; odd++) {
      gta6_frame(1920, 1080, 3840, 2160, .25f, -.25f);
      inputs[0x3e] = 1;
      u[0x9c] = odd == 0;
      u[0x1d0] = 1, u[0x1d1] = 0; /* images[6] */
      if (odd == 1)
        images[6][1] ^= 1u << 20;
      if (odd == 2)
        images[6][2] ^= 1;
      ncalls = 0;
      make(result, u, inputs);
      u[0x9c] = 0;
      must(s->common.frames == ++frames + 1 && !s->saved && !count(6),
           "kept as something else, another format, another size: no copy");
    }
    restored = again_runs;
    memcpy(before, u + 0x58, 48);
    again(u);
    must(again_runs == restored && !memcmp(before, u + 0x58, 48) && s->not_saved == second + 1u,
         "no picture kept: no old one is put back, and that is counted");
    *shift = 22;
    /* the game's own upscaler, whose layer needs the last draw from us */
    gta6_frame(1920, 1080, 3840, 2160, .25f, -.25f);
    s->common.want = 0;
    ncalls = 0;
    uint32_t handed = s->own_layers;
    make(result, u, inputs);
    must(s->common.frames == frames + 1 && base_runs == ran + 1 && !s->common.refused,
         "switched off: only the game's upscaler runs");
    if (!WITHOUT_LAYER) {
      must(s->own_layers == handed + 1 && !strcmp(layer_calls(), "xABCDtFtFGHIJED") &&
               !layer_told && inputs[0x60] == 1,
           "it is told of no extra layer, and that is made like the Pro's");
      must(numbers[16] == -.25f && *(int *)&numbers[18] == 1, "with the same numbers");
    }
    must(*(float *)(u + 0xb0) == -1 && *(uint32_t *)(u + 0xa8) == 2,
         "and it gives the textures the sharpness of 4K");
    again(u);
    must(again_runs == restored + 1, "standing still after its own picture: its own way");
    must(s->flags == 0x10100 && *shift == 23 && last(u) == own_last, "and it keeps its own books");
    s->common.want = 1;
    /* QSSR says no: the game's upscaler makes the same picture */
    gta6_frame(1920, 1080, 3840, 2160, .25f, -.25f);
    images[0][6] = images[4][6] = 2u << 20;
    memset(result, 0, sizeof result);
    make(result, u, inputs);
    must(s->common.refused == 1 && s->common.frames == frames + 1 && base_runs == ran + 2,
         "refused: the game's upscaler runs in the same frame");
    must(!memcmp(result, u + 0x58, sizeof result) && *shift == 24, "once, with its own answer");
    s->common.refused = s->common.streak = 0;
    s->common.want = 0;
    gta6_frame(1920, 1080, 3840, 2160, .25f, -.25f);
    make(result, u, inputs);
    must(s->common.frames == frames + 1 && base_runs == ran + 3 && *shift == 25,
         "switched off: only the game's upscaler");
    s->common.want = 1;
    gta6_frame(1920, 1080, 3840, 2160, .25f, -.25f);
    make(result, u, inputs);
    must(s->common.frames == frames + 2 && base_runs == ran + 3 && *shift == 26,
         "on again: only QSSR");
    /* the game made its images again */
    uint8_t *was;
    memcpy(&was, u + 0x58, 8), memcpy(u + 0x58, &(void *){textures[2]}, 8);
    gta6_frame(1920, 1080, 3840, 2160, .25f, -.25f);
    make(result, u, inputs);
    must(s->common.frames == frames + 2 && base_runs == ran + 4 && !s->run,
         "new images: the game's upscaler goes first");
    memcpy(second ? u + 0x70 : u + 0x58, &was, 8);
    make(result, u, inputs);
    for (int i = 0; i < 119; i++)
      make(result, u, inputs);
    must(s->common.frames == frames + 2, "and for a while");
    make(result, u, inputs);
    must(s->common.frames == frames + 3 && s->run == 120, "then QSSR comes back");
  }
}

static void gta_places(gta6_state *s) {
  for (int i = 0; i < 2; i++) {
    const uint32_t *d = images[(s->known[i] - textures[0]) / sizeof textures[0]];
    s->known_at[i] = (uint64_t)(d[1] & 0xff) << 32 | d[0];
  }
}

static void gta_agent(void) {
  gta6_state *s = (void *)fill(program, sizeof *s);
  s->common.last_step = QB_READY;
  s->execute = (void *)(program + GTA6_EXECUTE);
  int r;
  do
    r = ((int (*)(void))(con.qssr + qb_game_gta6.setup_off))();
  while (r == QB_AGAIN);
  if (r)
    stop(s->common.why);
  s->who[0].thread = (uint64_t)thread_pointer();
  s->who[0].ok = 1;
  s->run = 120;
  s->known[0] = textures[0], s->known[1] = textures[4];
  gta6_frame(1920, 1080, 3840, 2160, 0, 0); /* makes the images */
  gta_places(s);
  void *(*make)(void *, void *, void *) = (void *)(con.qssr + agent_offset(&qb_game_gta6, 0));
  for (unsigned i = 0; i < sizeof gta_scenes / sizeof *gta_scenes; i++) {
    const uint32_t *size = gta_drawn[i % 3];
    gta6_frame(size[0], size[1], 3840, 2160, gta_scenes[i].jx, gta_scenes[i].jy);
    inputs[0x3d] = (uint8_t)gta_scenes[i].reset;
    /* the game's own words come first: ours start behind them */
    uint32_t before = s->common.frames;
    make(result, program + GTA6_UPSCALER, inputs);
    if (s->common.frames != before + 1)
      stop(s->common.refusal);
    uint32_t *end = *(uint32_t **)(ctx + 0x12610 + 0x10);
    if (end - QSSR_FRAME_WORDS != commands + GAME_WORDS)
      printf("     ours start %ld words in\n", (long)(end - QSSR_FRAME_WORDS - commands));
    keep(end - QSSR_FRAME_WORDS);
  }
  gta_one_upscaler(s, make);
  s->common.want = 1;
  s->run = 120;
  s->known[0] = *(uint8_t **)(program + GTA6_UPSCALER + 0x58);
  s->known[1] = *(uint8_t **)(program + GTA6_UPSCALER + 0x70);
  gta_places(s);
  if (!WITHOUT_LAYER) {
    gta_layer(s, make);
    gta_camera_cut(s, make);
  }
  gta_remade(s, make);
  void (*scales)(void *) = (void *)(con.qssr + agent_offset(&qb_game_gta6, 3));
  scales(program + GTA6_UPSCALER);
  must(*(uint64_t *)(program + GTA6_SCALES) == 0x3f8000003f000000, "the scales are 1/2 and 1");
}

static void ff7r_agent(void) {
  uint8_t *game_at = fixed(0x300000000000, 0xeb00000, 3);
  static void *object[1];
  static int32_t values[2];
  pssr1_state *s = (void *)fill(game_at, sizeof(ff7r_state)); /* its first part */
  s->common.last_step = QB_QSSR_READY;
  object[0] = game_at + FF7R_METHOD_VT;
  *(void **)(game_at + FF7R_METHOD) = object;
  *(void **)(game_at + FF7R_METHOD + 8) = values;
  *(uint32_t *)(thread_pointer() - 0x60) = 2;
  int (*pad)(int, void *) =
      (void *)(con.qssr + agent_offset(&qb_game_ff7_rebirth, qb_game_ff7_rebirth.nhooks - 1));
  uint8_t data[0x200] = {0};
  for (int i = 0; i < 6000; i++)
    pad(0, data);
  if (s->common.step != QB_QSSR_READY)
    stop(s->common.why ? s->common.why : "not set up");
  s->on = 1;
  int (*dispatch)(void *, void *, void *) =
      (void *)(con.qssr + agent_offset(&qb_game_ff7_rebirth, 8));
  commands = fixed(0x320000000000, WORDS * 4, 3);
  for (unsigned i = 0; i < sizeof ff7r_scenes / sizeof *ff7r_scenes; i++) {
    struct {
      void *at;
      uint32_t words, zero;
    } packet = {commands, 0x3800, 0};
    uint8_t *block = ff7r_block(&ff7r_scenes[i]);
    set_exposure(block, i);
    if (dispatch(0, &packet, block))
      stop(s->common.refusal);
    keep(commands);
  }
}

static void sh2_agent(void) {
  const qb_game *g = sh2->game;
  program = fixed(0x300000000000, sh2->spare + QB_SPARE_LEN + 0x4000 & ~0x3fffu, 3);
  sh2_open();
  sh2_state *s = (void *)fill(program, sizeof *s);
  s->pssr.common.last_step = QB_QSSR_READY;
  int (*pad)(int, void *) = (void *)(con.qssr + agent_offset(g, g->nhooks - 1));
  uint8_t data[0x200] = {0};
  for (int i = 0; i < 6000; i++)
    pad(0, data);
  if (s->pssr.common.step != QB_QSSR_READY)
    stop(s->pssr.common.why ? s->pssr.common.why : "not set up");
  s->pssr.on = 1;
  int (*dispatch)(void *, void *, void *) = (void *)(con.qssr + agent_offset(g, 8));
  commands = fixed(0x320000000000, WORDS * 4, 3);
  for (unsigned i = 0; i < sizeof sh2_scenes / sizeof *sh2_scenes; i++) {
    struct {
      void *at;
      uint32_t words, zero;
    } packet = {commands, QSSR_FRAME_WORDS, 0};
    if (dispatch(0, &packet, sh2_block(&sh2_scenes[i])))
      stop(s->pssr.common.refusal);
    keep(commands);
  }
}

static void stellar_agent(void) {
  const qb_game *g = &qb_game_stellar_blade;
  program = fixed(0x300000000000, 0x8404000, 7);
  sb_open(M_BALANCED);
  sb_is_main = 1;
  sb_state *s = (void *)fill(program, sizeof *s);
  s->pssr.common.last_step = QB_QSSR_READY;
  int (*pad)(int, void *) = (void *)(con.qssr + agent_offset(g, g->nhooks - 1));
  uint8_t data[0x200] = {0};
  for (int i = 0; i < 6000; i++)
    pad(0, data);
  if (s->pssr.common.step != QB_QSSR_READY)
    stop(s->pssr.common.why ? s->pssr.common.why : "not set up");
  s->pssr.on = 1;
  int (*dispatch)(void *, void *, void *) = (void *)(con.qssr + agent_offset(g, 8));
  commands = fixed(0x320000000000, WORDS * 4, 3);
  for (unsigned i = 0; i < sizeof sb_scenes / sizeof *sb_scenes; i++) {
    struct {
      void *at;
      uint32_t words, zero;
    } packet = {commands, QSSR_FRAME_WORDS, 0};
    uint32_t frames = s->pssr.common.frames;
    /* its answer never tells an error */
    if (dispatch(0, &packet, sb_block(&sb_scenes[i], sb_exposures[i])) ||
        s->pssr.common.frames != frames + 1)
      stop(s->pssr.common.refusal);
    keep(commands);
  }
}

static void pragmata_agent(void) {
  const qb_game *g = &qb_game_pragmata;
  program = fixed(0x300000000000, 0xcb10000, 7);
  pg_open(), pg_make_graphics();
  pg_state *s = (void *)fill(program, sizeof *s);
  s->pssr.common.last_step = QB_QSSR_READY;
  int (*pad)(int, void *) = (void *)(con.qssr + agent_offset(g, g->nhooks - 1));
  uint8_t data[0x200] = {0};
  for (int i = 0; i < 6000; i++)
    pad(0, data);
  if (s->pssr.common.step != QB_QSSR_READY)
    stop(s->pssr.common.why ? s->pssr.common.why : "not set up");
  s->pssr.on = 1;
  int (*dispatch)(void *, void *, void *) = (void *)(con.qssr + agent_offset(g, 8));
  commands = fixed(0x320000000000, WORDS * 4, 3);
  for (unsigned i = 0; i < sizeof pg_scenes / sizeof *pg_scenes; i++) {
    struct {
      void *at;
      uint32_t words, zero;
    } packet = {commands, QSSR_FRAME_WORDS, 0};
    if (dispatch(0, &packet, pg_block(&pg_scenes[i])))
      stop(s->pssr.common.refusal);
    keep(commands);
  }
}

/* ---- straight to the library ---- */

static uint64_t direct_context(uint16_t ow, uint16_t oh, uint16_t w, uint16_t h) {
  uint64_t need[8] = {0}, block[2] = {0x10000000, 0}, context = 0;
  uint8_t par[0x40] = {0}, set[0x20] = {0};
  uint32_t four = 4;
  int32_t none = -1;
  void *blocks = block;
  uint64_t one = 1;
  if (((int (*)(void))(con.qssr + 0xd0))())
    stop("the library did not start");
  memcpy(par + 0x28, &ow, 2), memcpy(par + 0x2a, &oh, 2);
  memcpy(set, &four, 4), memcpy(set + 4, &w, 2), memcpy(set + 6, &h, 2), memcpy(set + 8, &none, 4);
  set[12] = 1;
  if (((int (*)(void *, void *, void *))(con.qssr + 0x150))(need, par, set))
    stop("the library does not say what memory it needs");
  block[1] = need[0];
  memcpy(par + 0x10, &blocks, 8), memcpy(par + 0x18, &one, 8);
  if (((int (*)(void *, void *, void *))(con.qssr + 0x3b0))(&context, par, set))
    stop("the library made no context");
  return context;
}
static void direct_frame(uint64_t context, uint32_t *at, const uint32_t size[2], const float n[8],
                         float exposure, int reset) {
  uint8_t d[0x80] __attribute__((aligned(16))) = {0};
  uint32_t reversed = 1;
  for (int i = 0; i < 4; i++) {
    void *p = images[i];
    memcpy(d + 8 * i, &p, 8);
  }
  memcpy(d + 0x30, &exposure, 4), memcpy(d + 0x3c, size, 8), memcpy(d + 0x44, n, 32);
  d[0x64] = (uint8_t)reset;
  memcpy(d + 0x68, &reversed, 4);
  struct {
    uint32_t *bottom, *top, *up, *down;
    uint64_t zero[3];
  } cb = {at, at + QSSR_FRAME_WORDS, at, at + QSSR_FRAME_WORDS, {0}};
  if (((int (*)(uint64_t, void *, void *, void *))(con.qssr + 0x5a0))(context, &cb, d, 0))
    stop("the library refused a frame");
  keep(at);
}
static void gta_direct(void) {
  uint64_t context = direct_context(3840, 2160, gta_size.in_w, gta_size.in_h);
  for (unsigned i = 0; i < sizeof gta_scenes / sizeof *gta_scenes; i++) {
    const gta_scene *s = &gta_scenes[i];
    const float n[8] = {-s->jx, -s->jy, 1, 1, 0, 0, .1f, 5000};
    const uint32_t *size = gta_drawn[i % 3];
    gta6_frame(size[0], size[1], 3840, 2160, s->jx, s->jy);
    direct_frame(context, commands + GAME_WORDS, size, n, 1, s->reset);
  }
}
static void ff7r_direct(void) {
  uint64_t context = direct_context(3840, 2160, 1920, 1080);
  commands = fixed(0x320000000000, WORDS * 4, 3);
  for (unsigned i = 0; i < sizeof ff7r_scenes / sizeof *ff7r_scenes; i++) {
    const ff7r_scene *s = &ff7r_scenes[i];
    ff7r_block(s);
    const float n[8] = {s->jx, s->jy, (float)s->w, -(float)s->h,
                        .01f,  -.02f, .1f,         __builtin_inff()};
    const uint32_t size[2] = {s->w, s->h};
    /* the agent's first frame always starts without history */
    direct_frame(context, commands, size, n, exposures[i % 5][2], s->reset || !i);
  }
}

static void sh2_direct(void) {
  uint64_t context = direct_context(3840, 2160, 1920, 1080);
  commands = fixed(0x320000000000, WORDS * 4, 3);
  for (unsigned i = 0; i < sizeof sh2_scenes / sizeof *sh2_scenes; i++) {
    const ff7r_scene *s = &sh2_scenes[i];
    sh2_block(s);
    const float n[8] = {s->jx, s->jy, -.5f * (float)s->w, .5f * (float)s->h, 0, 0, 10, 100000};
    const uint32_t size[2] = {s->w, s->h};
    direct_frame(context, commands, size, n, 1, s->reset || !i);
  }
}

static void stellar_direct(void) {
  uint64_t context = direct_context(3840, 2160, 1920, 1080);
  commands = fixed(0x320000000000, WORDS * 4, 3);
  for (unsigned i = 0; i < sizeof sb_scenes / sizeof *sb_scenes; i++) {
    const ff7r_scene *s = &sb_scenes[i];
    sb_block(s, 1);
    const float n[8] = {s->jx, s->jy, -.5f * (float)s->w, .5f * (float)s->h, 0, 0, 10, 100000};
    const uint32_t size[2] = {s->w, s->h};
    direct_frame(context, commands, size, n, sb_exposures[i], s->reset || !i);
  }
}

static void pragmata_direct(void) {
  uint64_t context = direct_context(3840, 2160, 1920, 1080);
  commands = fixed(0x320000000000, WORDS * 4, 3);
  for (unsigned i = 0; i < sizeof pg_scenes / sizeof *pg_scenes; i++) {
    const ff7r_scene *s = &pg_scenes[i];
    pg_block(s);
    const float n[8] = {s->jx, s->jy, 1, 1, 0, 0, .1f, 5000};
    const uint32_t size[2] = {s->w, s->h};
    direct_frame(context, commands, size, n, 1, s->reset || !i);
  }
}

int main(int argc, char **argv) {
  if (argc != 5)
    return 2;
  int gta = !strcmp(argv[2], "gta6"), agent = !strcmp(argv[3], "agent");
  int is_sh2 = !strncmp(argv[2], "sh2", 3), is_sb = !strcmp(argv[2], "stellar");
  int is_pg = !strcmp(argv[2], "pragmata");
  if (!strcmp(argv[2], "sh2-107"))
    sh2 = &sh2_107;
  const qb_game *g = gta      ? &qb_game_gta6
                     : is_sh2 ? sh2->game
                     : is_sb  ? &qb_game_stellar_blade
                     : is_pg  ? &qb_game_pragmata
                              : &qb_game_ff7_rebirth;
  agent_code a = {g->image.text, g->image.rodata, (uint32_t)g->image.text_len,
                  (uint32_t)g->image.rodata_len};
  out = fopen(argv[4], "wb");
  console_other_agc = getenv("OTHER_AGC");
  if (gta)
    gta6_open();
  console_open(&con, argv[1], &a);
  if (is_sh2)
    agent ? sh2_agent() : sh2_direct();
  else if (is_sb)
    agent ? stellar_agent() : stellar_direct();
  else if (is_pg)
    agent ? pragmata_agent() : pragmata_direct();
  else
    gta ? (agent ? gta_agent() : gta_direct()) : (agent ? ff7r_agent() : ff7r_direct());
  fclose(out);
  return 0;
}
