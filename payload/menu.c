/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "menu.h"
#include "firmware.h"
#include "log.h"
#include "new_version.h"
#include "version.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const menu_live *live;
static int (*change)(qb_settings);
static const char *seen_name, *seen_title;

void menu_game(const menu_live *l, int (*c)(qb_settings)) {
  live = l;
  change = c;
}

void menu_seen(const char *name, const char *title) {
  seen_name = name;
  seen_title = title;
}

/* ---- text that never goes past its room ---- */

typedef struct {
  char *at;
  size_t left;
  int full;
} text;

__attribute__((format(printf, 2, 3))) static void add(text *t, const char *format, ...) {
  va_list args;
  va_start(args, format);
  int n = vsnprintf(t->at, t->left, format, args);
  va_end(args);
  if (n < 0 || (size_t)n >= t->left) {
    t->full = 1;
    t->left = 0;
    return;
  }
  t->at += n;
  t->left -= (size_t)n;
}
static void add_string_n(text *t, const char *s, size_t n) {
  add(t, "\"");
  for (; n; s++, n--) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\')
      add(t, "\\%c", c);
    else
      add(t, c < ' ' || c > '~' ? "?" : "%c", c);
  }
  add(t, "\"");
}

static void add_string(text *t, const char *s) {
  add_string_n(t, s, strlen(s));
}

/* ---- what is shown ---- */

/* Several versions of a game share their title and their settings: the first one stands for all. */
static int is_first(int i) {
  for (int k = 0; k < i; k++)
    if (!strcmp(qb_games[k]->title, qb_games[i]->title))
      return 0;
  return 1;
}
static int runs(const qb_game *g) {
  return live && !strcmp(live->game->title, g->title);
}
static int has_size(const qb_game *g, int lines) {
  for (int i = 0; i < QB_MAX_SIZES && g->sizes[i]; i++)
    if (g->sizes[i] == lines)
      return 1;
  return 0;
}

static const char *what_happens(const qb_state *s) {
  const qb_game *g = live->game;
  if (s->step == QB_FAILED)
    return "QSSR could not be set up. The log says why";
  if (s->step != QB_READY)
    return "Getting ready";
  if (g->stock_size && s->height == g->stock_size)
    return "The game as it is, without QSSR";
  if (s->tripped)
    return "QSSR refused several frames and went off";
  if (!s->want)
    return "QSSR is off";
  return s->drawing ? "QSSR is on" : "QSSR waits for a picture it can use";
}

static void add_live(text *t) {
  const qb_state *s = live->state;
  uint32_t most = live->game->most_size_changes;
  add(t, ",\"live\":{\"title\":");
  add_string(t, live->game->title);
  add(t, ",\"runs\":"); /* for the report */
  add_string(t, live->title);
  add(t, ",\"what\":");
  add_string(t, what_happens(s));
  add(t, ",\"rate\":%d,\"lines\":%u,\"refused\":%u,\"waits\":%d,\"left\":%d}", live->rate,
      s->step == QB_READY && (s->drawing || live->game->counts_pictures) ? s->height : 0,
      s->refused, live->waits && s->step != QB_FAILED,
      !most                    ? -1
      : s->size_changes < most ? (int)(most - s->size_changes)
                               : 0);
}

static void add_game(text *t, const qb_game *g) {
  qb_settings s = runs(g) ? live->chosen : settings_look(g->title);
  int on = s.on >= 0 ? s.on : !g->starts_off;
  int sharpness = s.sharpness >= 0 ? s.sharpness : (int)g->sharpness;
  if (runs(g) && live->state->step == QB_READY)
    on = live->waits && s.on >= 0 ? s.on : live->state->want != 0; /* it may go off by itself */
  add(t, "{\"title\":");
  add_string(t, g->title);
  add(t, ",\"name\":");
  add_string(t, g->name);
  add(t,
      ",\"on\":%d,\"usual\":%d,\"sharpness\":%d,\"size\":%d,\"stock\":%d,"
      "\"buttons\":%d,\"sizes\":[",
      on != 0, !g->starts_off, sharpness * 100 / QB_SHARPEST,
      has_size(g, s.size) ? s.size : g->sizes[0], g->stock_size, s.buttons != 0);
  for (int i = 0; i < QB_MAX_SIZES && g->sizes[i]; i++)
    add(t, "%s%d", i ? "," : "", g->sizes[i]);
  add(t, "]}");
}

static void add_lines(text *t, const char *lines) {
  add(t, "[");
  for (const char *l = lines; *l;) {
    size_t n = strcspn(l, "\n");
    add(t, l == lines ? "" : ",");
    add_string_n(t, l, n);
    l += n + (l[n] == '\n');
  }
  add(t, "]");
}

static void add_firmware(text *t) {
  static const char *const states[] = {
      [FIRMWARE_KNOWN] = "known",   [FIRMWARE_PASSED] = "passed",   [FIRMWARE_NEW] = "new",
      [FIRMWARE_FAILED] = "failed", [FIRMWARE_STOPPED] = "stopped",
  };
  const firmware_facts *f = firmware_look();
  add(t, ",\"version\":");
  add_string(t, QB_VERSION);
  add(t, ",\"firmware\":{\"version\":");
  add_string(t, f->version);
  add(t, ",\"state\":\"%s\",\"result\":", states[f->state]);
  add_string(t, f->result);
  add(t, ",\"report\":");
  add_lines(t, f->report);
  add(t, "}");
}

size_t menu_json(char *to, size_t room) {
  text t = {to, room, 0};
  add(&t, "{\"games\":[");
  for (int i = 0, n = 0; qb_games[i]; i++)
    if (is_first(i)) {
      add(&t, n++ ? "," : "");
      add_game(&t, qb_games[i]);
    }
  add(&t, "],\"messages\":[");
  const char *m;
  for (int i = 0; (m = log_shown(i)); i++) {
    add(&t, i ? "," : "");
    add_string(&t, m);
  }
  add(&t, "]");
  add_firmware(&t);
  add(&t, ",\"look\":"); /* at a version of a game that nobody has added yet */
  add_lines(&t, new_version_report());
  add(&t, ",\"notes\":["); /* what the last look at a game found */
  const char *n;
  for (int i = 0; (n = log_note_line(i)); i++) {
    add(&t, i ? "," : "");
    add_string(&t, n);
  }
  add(&t, "]");
  if (live)
    add_live(&t);
  if (seen_title) {
    add(&t, ",\"seen\":{\"name\":");
    add_string(&t, seen_name);
    add(&t, ",\"title\":");
    add_string(&t, seen_title);
    add(&t, "}");
  }
  add(&t, "}");
  return t.full ? 0 : (size_t)(t.at - to);
}

/* ---- what is changed ---- */

int menu_set(const char *title, const char *name, int value) {
  const qb_game *g = 0;
  qb_settings s = QB_NOT_CHOSEN;
  if (!strcmp(title, "firmware") && !strcmp(name, "again") && value == 1) {
    firmware_again();
    return MENU_DONE;
  }
  for (int i = 0; qb_games[i] && !g; i++)
    if (!strcmp(qb_games[i]->title, title))
      g = qb_games[i];
  if (!g)
    return MENU_WRONG;
  if (!strcmp(name, "on") && (value == 0 || value == 1))
    s.on = value;
  else if (!strcmp(name, "buttons") && (value == 0 || value == 1))
    s.buttons = value;
  else if (!strcmp(name, "sharpness") && value >= 0 && value <= 100 && value % 10 == 0)
    s.sharpness = value * QB_SHARPEST / 100;
  else if (!strcmp(name, "size") && has_size(g, value))
    s.size = value;
  else
    return MENU_WRONG;
  int bad = runs(g) ? change(s) : settings_save(g->title, g->name, s);
  return bad ? MENU_NOT_SAVED : MENU_DONE;
}
