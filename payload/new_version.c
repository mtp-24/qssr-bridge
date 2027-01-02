/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "new_version.h"
#include "log.h"
#include "process.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { VERSION_LEN = 16, TABLE_LEN = 0x200, TRIES = 3 };

static char report[8000];
static size_t report_len;
static int is_cut;
static uint32_t imports;
static char version[VERSION_LEN];
/* the game of the last look: title, version and imports */
static struct {
  char game[64];
  int tries, is_new, is_done;
} last;

/* ---- the report ---- */

__attribute__((format(printf, 1, 2))) static void add(const char *format, ...) {
  static const char cut[] = "\n(cut)\n";
  char text[256];
  va_list args;
  va_start(args, format);
  int n = vsnprintf(text, sizeof text, format, args);
  va_end(args);
  if (is_cut || n < 0 || (size_t)n >= sizeof text)
    return;
  is_cut = report_len + (size_t)n + sizeof cut > sizeof report;
  strcpy(report + report_len, is_cut ? cut : text);
  report_len += strlen(report + report_len);
}
static void start_report(void) {
  report[0] = 0;
  report_len = 0;
  is_cut = 0;
}
static int visible;
void new_version_begin(void) {
  visible = 0; /* keep the cached search for a repeat launch, but hide it in another game */
}
const char *new_version_report(void) {
  return visible ? report : "";
}

/* ---- is it one? ---- */

int new_version_is(const qb_game *g, const char *title, int failed_checks) {
  process_facts f;
  int same_imports = 0, same_version = 0;
  if (!g->marks || process_look(&f) || !f.imports)
    return 0;
  imports = f.imports;
  process_describe(version, sizeof version);
  for (int i = 0; qb_games[i]; i++) {
    if (strcmp(qb_games[i]->title, g->title))
      continue;
    same_imports |= qb_games[i]->imports == imports;
    same_version |= !strncmp(version, qb_games[i]->version, strlen(qb_games[i]->version));
  }
  int is_numbered = version[0] >= '0' && version[0] <= '9';
  return failed_checks || !same_imports || (is_numbered && !same_version) ||
         strcmp(title, g->title) != 0;
}

/* ---- the look ---- */

static const char *name_of(const qb_marks *m, uint32_t known, const qb_found *found, uint32_t *at) {
  for (int i = 0; i < m->nplaces; i++)
    if (m->known[i] == known && search_is_sure(&found[i])) {
      *at = found[i].at;
      return m->names[i];
    }
  return 0;
}

/* Where our hooks go in: does the table still hold, at the same distance from its start, the
 * function we found by itself? Two ways to the same answer. */
static void add_tables(const qb_game *g, const qb_found *found) {
  for (int i = 0; i < g->nhooks; i++) {
    const qb_hook *h = &g->hooks[i];
    uint32_t table = 0, function = 0, known = 0;
    uint64_t now = 0;
    if (h->library || !name_of(g->marks, h->stock_off, found, &function))
      continue;
    for (int k = 0; k < g->marks->nplaces; k++) /* the nearest place before it */
      if (g->marks->known[k] <= h->off && h->off - g->marks->known[k] < TABLE_LEN &&
          g->marks->known[k] > known)
        known = g->marks->known[k];
    if (!known || !name_of(g->marks, known, found, &table))
      continue;
    uint64_t base = process_base();
    int bad = process_data.read(base + table + (h->off - known), &now, 8);
    add("table +%x: %s\n", h->off - known,
        bad                      ? "can't be read"
        : now == base + function ? "right"
                                 : "holds something else");
  }
}

static void add_places(const qb_marks *m, const qb_found *found) {
  int in_line = 0;
  for (int i = 0; i < m->nplaces; i++) {
    const qb_found *f = &found[i];
    if (!f->votes)
      add("%s -", m->names[i]);
    else if (!f->direct)
      add("%s %x ~%d", m->names[i], f->at, f->votes);
    else if (f->other)
      add("%s %x %d:%d", m->names[i], f->at, f->votes, f->other);
    else
      add("%s %x %d", m->names[i], f->at, f->votes);
    in_line = (in_line + 1) % 4;
    add("%s", in_line && i + 1 < m->nplaces ? ", " : "\n");
  }
}

/* Include bytes for sure places and for uncontested validation-site candidates. Keep the
 * candidates labelled so a developer can verify the instructions before using them. */
static void add_bytes(const qb_marks *m, const qb_found *found) {
  uint64_t base = process_base();
  for (int i = 0; i < m->nplaces; i++) {
    uint8_t b[32];
    const qb_found *f = &found[i];
    int sure = search_is_sure(f);
    int candidate = f->votes && !f->other && !strncmp(m->names[i], "CHECK_", 6);
    size_t n = sure ? sizeof b : 8;
    if ((!sure && !candidate) || process_read_code(base + f->at, b, n))
      continue;
    add("%s%s %x:", sure ? "" : "candidate ", m->names[i], f->at);
    for (size_t k = 0; k < n; k++)
      add(" %02x", b[k]);
    add("\n");
  }
}

static void say_report(void) {
  for (const char *l = report; *l;) {
    size_t n = strcspn(l, "\n");
    say("new version: %.*s", (int)n, l);
    l += n + (l[n] == '\n');
  }
}

/* The same program after all, and something else in it is not as we expect: another mod? */
static int is_known_program(const qb_marks *m, const qb_found *found, int sure) {
  int moved = 0;
  for (int i = 0; i < m->nplaces; i++)
    moved += found[i].votes && found[i].at != m->known[i];
  return !moved && sure > m->nplaces / 2;
}

int new_version_look(const qb_game *g, const char *title, int (*go_on)(void)) {
  static qb_found found[QB_MAX_PLACES];
  const search_reader r = {process_read_code, go_on};
  const qb_hook *pad = &g->hooks[g->nhooks - 1];
  char now[sizeof last.game];
  int sure = 0;
  snprintf(now, sizeof now, "%s %s %u", title, version, imports);
  if (strcmp(now, last.game)) {
    memset(&last, 0, sizeof last);
    strcpy(last.game, now);
    start_report(); /* that one was of another game */
  }
  visible = 1;
  if (last.is_done || last.tries >= TRIES)
    return last.is_new;
  tell("%s %s: QSSR stays off. We look at the game to help add this version: please keep it open",
       g->name, version);
  uint64_t base = process_base();
  uint32_t len = base ? process_code_len() : 0;
  long unread = base && len ? search_code(g->marks, &r, base, len, found) : 0;
  if (base && len && unread >= 0) {
    long u = search_strings(g->marks, &r, &process_data, base, len, found);
    if (u < 0 || u > unread)
      unread = u;
  }
  if (unread < 0 || !go_on()) {
    say("new version: the game was closed during the look");
    return last.is_new;
  }
  last.tries++;
  last.is_done = len && !unread;
  if (!len)
    memset(found, 0, sizeof found);
  for (int i = 0; i < g->marks->nplaces; i++)
    sure += search_is_sure(&found[i]);
  start_report();
  if (is_known_program(g->marks, found, sure)) {
    say("%s, version %s, %u imports: the program is that of %s", title, version, imports,
        g->version);
    tell("this is the %s %s we know, but something in it is different: another mod?", g->name,
         g->version);
    return last.is_new = 0;
  }
  last.is_new = 1;
  add("%s %s, version %s, %u imports, compared with %s\n", g->name, title, version, imports,
      g->version);
  add("sure of %d of %d places; %u KB of code, %ld unread%s\n", sure, g->marks->nplaces,
      len / 1024 + (len % 1024 != 0),
      unread, unread || !len ? ": not certain" : "");
  add("controller import: %x\n", pad->nid ? process_import_find(pad->nid) : 0);
  for (int i = 0; i < g->nhooks - 1; i++) {
    const qb_hook *h = &g->hooks[i];
    if (h->nid)
      add("import %s: %x\n", h->nid, process_import_find(h->nid));
  }
  add_tables(g, found);
  add_places(g->marks, found);
  add_bytes(g->marks, found);
  say_report();
  tell("done: %d of %d places found. Please send the report on the settings page, then we can add "
       "this version of %s",
       sure, g->marks->nplaces, g->name);
  return 1;
}
