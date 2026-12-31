/* Every game's description, without any Sony file: mistakes that would otherwise show only on a
 * console, or hide another game. SPDX-License-Identifier: GPL-3.0-or-later */
#include "../payload/game.h"
#include "../payload/log.h"
#include "../payload/thread.h"
#include <stdio.h>
#include <string.h>

enum { PAGE = 0x4000 };

static int bad;
static void check(int good, const qb_game *g, const char *what) {
  if (!good)
    printf("FAIL %s %s (%s): %s\n", g->name, g->version, g->title, what);
  bad |= !good;
}
void say(const char *f, ...) {
  (void)f;
}
void tell(const char *f, ...) {
  (void)f;
}

static int is_title(const char *t) {
  return strlen(t) == 9 && strspn(t, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") == 4 &&
         strspn(t + 4, "0123456789") == 5;
}

static int is_in_agent(const qb_game *g, uint32_t off) {
  return off >= QSSR_TEXT_ROOM && off - QSSR_TEXT_ROOM < g->image.text_len;
}

static void hooks(const qb_game *g) {
  check(g->nhooks > 0 && g->nhooks <= QB_MAX_HOOKS, g, "too many hooks, or none");
  if (g->nhooks <= 0 || g->nhooks > QB_MAX_HOOKS)
    return;
  for (int i = 0; i < g->nhooks; i++) {
    const qb_hook *h = &g->hooks[i];
    check(is_in_agent(g, h->agent_off), g, "a hook does not lead into the agent");
    check(!h->library || h->nid, g, "a hook on an import has no function id");
    for (int k = 0; k < i; k++)
      check(h->off != g->hooks[k].off, g, "two hooks on one place");
  }
  const qb_hook *last = &g->hooks[g->nhooks - 1];
  check(last->nid && !strcmp(last->nid, "YndgXqQVV7c") && last->library &&
            !strcmp(last->library, "libScePad.sprx"),
        g, "the last hook must be scePadReadState");
}

static void one(const qb_game *g) {
  check(is_title(g->title), g, "a title id is four capitals and five digits");
  check(!g->other_titles[QB_MAX_TITLES], g, "too many titles");
  for (int i = 0; i < QB_MAX_TITLES && g->other_titles[i]; i++)
    check(is_title(g->other_titles[i]) && strcmp(g->other_titles[i], g->title), g,
          "another region's title id is wrong");
  check(g->imports > 0, g, "the number of imports is missing");
  check(g->image.text_len && g->image.rodata_len, g, "the agent is empty");
  check(g->state_len >= sizeof(qb_state) && g->state_len <= QSSR_STATE_ROOM, g,
        "the state's size can't be right");
  check(g->spare_off && g->spare_off / PAGE == (g->spare_off + QB_SPARE_LEN - 1) / PAGE, g,
        "the spare bytes must lie in one 16 KB page");
  check(g->fill_state != 0, g, "fill_state is missing");
  check(!g->setup_off || is_in_agent(g, g->setup_off), g, "setup_off is not in the agent");
  hooks(g);
}

static int has_title(const qb_game *g, const char *t) {
  int found = !strcmp(g->title, t);
  for (int i = 0; i < QB_MAX_TITLES && g->other_titles[i]; i++)
    found |= !strcmp(g->other_titles[i], t);
  return found;
}

static void two(const qb_game *a, const qb_game *b) {
  int shared = has_title(a, b->title);
  for (int i = 0; i < QB_MAX_TITLES && b->other_titles[i]; i++)
    shared |= has_title(a, b->other_titles[i]);
  check(!shared || !strcmp(a->title, b->title), b, "another game has one of its title ids");
  if (strcmp(a->title, b->title))
    return;
  check(a->imports != b->imports, b, "another version has the same title and number of imports");
  check(!a->early && !b->early, b, "a game with several versions can't have an early step");
}

int main(void) {
  int n = 0;
  for (; qb_games[n]; n++) {
    one(qb_games[n]);
    for (int i = 0; i < n; i++)
      two(qb_games[i], qb_games[n]);
  }
  if (!n || n > QB_MAX_GAMES)
    bad = 1, printf("FAIL %d games: there must be 1 to %d\n", n, QB_MAX_GAMES);
  printf("%s %d game descriptions\n", bad ? "FAIL" : "ok  ", n);
  return bad;
}
