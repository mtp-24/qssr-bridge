/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "hooks.h"
#include "log.h"
#include <string.h>

static int odd[QB_MAX_HOOKS]; /* how often in a row each held something unknown */

const char *hooks_check(const qb_game *g, const qb_place *p, const uint64_t *stock) {
  for (int i = 0; i < g->nhooks; i++) {
    uint64_t now = 0;
    if (read_surely(p->data, p->base + g->hooks[i].off, &now, 8))
      return "a place in the game can't be read";
    if (stock[i] && now == stock[i])
      continue;
    log_note("%s holds %lx, expected %lx", g->hooks[i].name, (long)now, (long)stock[i]);
    return "a place in the game is not as expected: another mod may use it";
  }
  return 0;
}

static int set(const qb_place *p, const qb_hook *h, uint64_t value) {
  for (int i = 0; i < 3; i++)
    if (!write_surely(p->data, p->base + h->off, &value, 8))
      return 0;
  say("%s could not be set to %lx", h->name, (long)value);
  return -1;
}

const char *hooks_install(const qb_game *g, const qb_place *p, const uint64_t *stock,
                          uint64_t library, int *left) {
  int n = 0, bad = 0;
  *left = 0;
  memset(odd, 0, sizeof odd);
  while (!bad && n < g->nhooks) {
    bad = set(p, &g->hooks[n], library + g->hooks[n].agent_off);
    n++;
  }
  if (!bad)
    return 0;
  while (n-- > 0)
    if (set(p, &g->hooks[n], stock[n]))
      *left = 1;
  return "a place in the game could not be changed";
}

int hooks_look_after(const qb_game *g, const qb_place *p, const uint64_t *stock,
                     const uint64_t *real, uint64_t library) {
  int bad = 0;
  for (int i = 0; i < g->nhooks; i++) {
    const qb_hook *h = &g->hooks[i];
    uint64_t now = 0;
    if (read_surely(p->data, p->base + h->off, &now, 8))
      continue; /* look again later */
    if (now == library + h->agent_off) {
      odd[i] = 0;
      continue;
    }
    /* an import that was not linked yet may get linked now */
    int is_stock = now == stock[i] || (real[i] && now == real[i]);
    if (!odd[i])
      say("%s holds %lx %s", h->name, (long)now, is_stock ? "again" : "now, unknown");
    if (is_stock && !set(p, h, library + h->agent_off)) {
      say("  ours is back");
      odd[i] = 0;
      continue;
    }
    int is_controller = i == g->nhooks - 1;
    if (odd[i] < 5)
      odd[i]++;
    if (odd[i] >= 5 && !is_controller)
      bad = -1;
  }
  return bad;
}
