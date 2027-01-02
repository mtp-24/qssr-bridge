/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "session.h"
#include "agc.h"
#include "firmware.h"
#include "game.h"
#include "hooks.h"
#include "log.h"
#include "marker.h"
#include "menu.h"
#include "mount.h"
#include "needs.h"
#include "new_version.h"
#include "process.h"
#include "program.h"
#include "settings.h"
#include "store.h"
#include "thread.h"
#include "web.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define SHOWN_AS  "qssrbridge" /* the library's folder as the game sees it */
#define LOAD_PATH "/" SHOWN_AS "/" COPY_NAME
_Static_assert(sizeof LOAD_PATH <= SPARE_PATH_LEN, "must fit");

enum {
  LOOKS = 20, /* half a second apart: this long the imports must stay the same */
  EARLY_MS = 15000,
  LOAD_STACK = 0x10000,
  SET_UP_STACK = 0x18000,
  THREAD_STACK = 0x80000,
};

int session_stage = QB_STAGE_ALL;

static const qb_game *game;
static char title[TITLE_LEN + 1]; /* of the game that runs: game->title, or another region's */
static qb_place place;
static uint64_t stock[QB_MAX_HOOKS]; /* what the hooked places hold without us */
static uint64_t real[QB_MAX_HOOKS];  /* what our code calls instead: never a "link me" stub */
static qb_agc_places agc_places;
static uint32_t sdk[2];
static unsigned stand_ins; /* for functions the console lacks */
static const char *library_folder;
static uint64_t unsure;         /* since when it can't be told whether the game runs; 0 = it can */
static const qb_game *unsuited; /* prepared in vain: its graphics library was too old, say */
static int left_alone;          /* the last game was refused and may still run */
static int games_before;

typedef struct {
  thread_functions thread;
  uint64_t direct_size, load, available, allocate, query, agc, agc_init;
} functions;

/* ---- ends ---- */

/* Something is, or may be, left behind: the marker stays, so the next run asks for a restart. */
static _Noreturn void stop(const char *what) {
  say("END badly: %s", what);
  tell("%s. QSSR Bridge has stopped: to use it again, restart the console, then send it", what);
  session_leave(2);
}

/* The game is as it was, or gone. */
static _Noreturn void end_well(const char *what) {
  if (mount_remove())
    stop("a folder is left in the game: close the game");
  say("END %s", what);
  tell("%s", what);
  marker_clear();
  session_leave(0);
}

/* what the player chose in this game */
static qb_settings chosen;
static uint64_t save_again; /* when to try once more; 0: all is saved */
static int told_unsaved;

static _Noreturn void end_with_game(void) {
  if (save_again)
    settings_save(game->title, game->name, chosen);
  save_again = 0;
  if (mount_remove())
    stop("the game is gone and a folder is left behind");
  if (process_was_closed())
    end_well(session_stage == QB_STAGE_ALL
                 ? "the game was closed. Ready for the next one"
                 : "the game was closed. Send this again before the next one");
  stop("the game CRASHED or ended in an unknown way");
}

static int undo_early(void) {
  return game && game->undo && place.base && game->undo(&place);
}

/* What fails may only have failed because the game is being closed: its memory goes first. */
static _Noreturn void end_badly(const char *what) {
  undo_early(); /* the message asks to close the game anyway */
  for (int i = 0; i < 80; i++) {
    if (process_alive() == 0)
      end_with_game();
    sleep_ms(100);
  }
  stop(what);
}

/* Before anything was changed, or when it is put back. If the game is gone, that is the reason for
 * whatever failed. */
static _Noreturn void leave_alone(const char *why) {
  if (process_alive() == 0)
    end_with_game();
  left_alone = 1;
  if (undo_early() && unsuited != game)
    tell("close the game and open it again: this start was prepared for QSSR");
  end_well(why);
}

static _Noreturn void leave_version(const char *why);

static void look_whether_it_runs(void) {
  int alive = process_alive();
  if (alive == 1) {
    unsure = 0;
    return;
  }
  if (alive == 0)
    end_with_game();
  if (!unsure)
    unsure = now_ms();
  if (now_ms() - unsure < 10000)
    return;
  if (mount_remove())
    end_badly("a folder is left in the game: close the game");
  end_badly("the list of programs can't be read any more: close the game");
}

/* Every wait notices the game's end. */
static void wait(int ms) {
  sleep_ms(ms);
  look_whether_it_runs();
}
/* The settings page is answered here, so this one is only for moments when nothing is half done. */
static void idle(int ms) {
  web_wait(ms);
  look_whether_it_runs();
}

static int may_look_on(void) {
  idle(1);
  for (int i = 0; i < 3; i++) { /* the list of programs may fail to be read once */
    if (process_is_whole())
      return 1;
    wait(50);
  }
  return 0;
}
/* It is not a version we know, or something else changed it. In a new one we look for what we need.
 * The run marker, if set, stays until then: should the look stop the console, we know. */
static _Noreturn void leave_after_version_look(const char *why, int failed_checks) {
  if (new_version_is(game, title, failed_checks)) {
    if (undo_early()) /* the search is for the game's own code */
      tell("this start was prepared for QSSR. Close the game and open it again, after the look");
    if (new_version_look(game, title, may_look_on))
      why = "this version of the game is not supported yet. QSSR stays off";
  }
  leave_alone(why);
}

static _Noreturn void leave_version(const char *why) {
  leave_after_version_look(why, 0);
}

/* ---- waiting for a game ---- */

static int has_title(const qb_game *g, const char *t) {
  int found = !strcmp(g->title, t);
  for (int i = 0; i < QB_MAX_TITLES && g->other_titles[i]; i++)
    found |= !strcmp(g->other_titles[i], t);
  return found;
}

/* An unknown title runs. Its program is read (only): if it is exactly one game we know, that one
 * is chosen and "the game" is set to it. 0 = not known, or not the only one. Games with an `early`
 * step are not matched this way: their memory is changed before their imports can be read. */
static const qb_game *match_unknown(int pid, const char *title) {
  process_facts facts;
  process_choose(pid, title);
  if (process_look_pid(pid, &facts) || !facts.base || !facts.imports)
    return 0;
  const qb_game *found = 0;
  for (int i = 0; qb_games[i]; i++) {
    const qb_game *g = qb_games[i];
    const qb_hook *pad = &g->hooks[g->nhooks - 1]; /* the controller read */
    int ok = !g->early && g->imports == facts.imports && pad->nid &&
             process_import_is(pad->off, pad->nid);
    for (int k = 0; ok && k < g->nchecks; k++) {
      const qb_check *c = &g->checks[k];
      uint8_t now[sizeof c->bytes];
      ok = !read_surely(&process_code, facts.base + c->off, now, sizeof now) &&
           !memcmp(now, c->bytes, sizeof now);
    }
    if (!ok)
      continue;
    if (found)
      return 0; /* two games agree: too much to know by this alone */
    found = g;
  }
  return found;
}

static void choose_game(void) {
  const char *titles[QB_MAX_GAMES * (QB_MAX_TITLES + 1) + 1] = {0};
  char other[TITLE_LEN + 1] = "", told[TITLE_LEN + 1] = "";
  int pid, n = 0, waiting = 0, first = !games_before++;
  for (int i = 0; i < QB_MAX_GAMES && qb_games[i]; i++) {
    titles[n++] = qb_games[i]->title;
    for (int k = 0; k < QB_MAX_TITLES && qb_games[i]->other_titles[k]; k++)
      titles[n++] = qb_games[i]->other_titles[k];
  }
  while ((pid = process_find(titles, title, other)) <= 0) {
    if (pid == 0 && other[0]) {
      int upid = process_pid_of(other);
      game = upid > 0 ? match_unknown(upid, other) : 0;
      if (game) {
        say("%s is %s, known by its program", other, game->name);
        log_note_reset();
        strlcpy(title, other, sizeof title);
        return;
      }
      if (strcmp(other, told)) {
        if (!told[0] && first)
          tell("%s is not a game this knows. Waiting for one", other);
        say("running: %s", other);
        memcpy(told, other, sizeof told);
      }
    } else if (pid == 0 && !other[0] && !waiting++) {
      first ? tell("ready: open your game now") : say("waiting for the next game");
    }
    web_wait(50); /* GTA 6 has to be seen early */
  }
  process_choose(pid, title);
  log_note_reset();
  for (int i = 0; i < QB_MAX_GAMES && qb_games[i]; i++)
    if (has_title(qb_games[i], title))
      game = qb_games[i];
}

static void do_early(void) {
  uint64_t from = now_ms();
  int r = QB_EARLY_AGAIN;
  if (!game->early)
    return;
  if (unsuited == game) {
    say("not prepared: last time it lacked something. We look again");
    return;
  }
  if (marker_set(game->name))
    leave_alone("the run marker can't be written: is there free space?");
  while (r == QB_EARLY_AGAIN && now_ms() - from < EARLY_MS) {
    place.base = process_base();
    if (place.base)
      r = game->early(&place);
    if (r == QB_EARLY_AGAIN)
      wait(20);
  }
  say("the early step: answer %d after %ld ms", r, (long)(now_ms() - from));
  if (r == QB_EARLY_TOO_LATE)
    leave_alone("too late for this game: close it and open it again");
  if (r == QB_EARLY_AGAIN)
    leave_version("the game is not as expected: another version, or another mod? QSSR stays off");
  if (r == QB_EARLY_FAILED)
    end_badly("the game could not be prepared: close the game");
}

/* Which of the versions we know? They have the same title but not the same number of imports, which
 * can be read as soon as the program is loaded. A number we don't know must be read twice in a row
 * before it counts. With only one version, check_all() finds out. */
static void choose_version(void) {
  int versions = 0;
  uint32_t last = 0;
  for (int i = 0; i < QB_MAX_GAMES && qb_games[i]; i++)
    versions += !strcmp(qb_games[i]->title, game->title);
  if (versions < 2)
    return;
  for (int tries = 0; tries < 240; tries++) { /* two minutes, as for the imports */
    process_facts facts;
    wait(500);
    if (process_look(&facts) || !facts.base || !facts.imports) {
      last = 0;
      continue;
    }
    for (int i = 0; i < QB_MAX_GAMES && qb_games[i]; i++)
      if (!strcmp(qb_games[i]->title, game->title) && qb_games[i]->imports == facts.imports) {
        game = qb_games[i];
        say("this is version %s", game->version);
        return;
      }
    if (facts.imports == last)
      leave_version("another version of the game than the ones this knows. QSSR stays off");
    last = facts.imports;
  }
  leave_alone("the game's program can't be read. QSSR stays off");
}

/* The controller read is the last hook, and the one that lets us in. */
static const qb_hook *controller(void) {
  return &game->hooks[game->nhooks - 1];
}

/* Until the system has linked the program, and ten seconds more: its libraries are in by then. */
static void wait_for_imports(void) {
  const qb_hook *c = controller();
  uint64_t until = now_ms() + 120000, base = 0;
  for (int good = 0; good < LOOKS;) {
    uint64_t now = 0;
    if (now_ms() > until) {
      uint64_t want = place.base ? process_function(c->library, c->nid) : 0;
      int unread = process_data.read(place.base + c->off, &now, 8);
      log_note("controller import: %s slot 0x%x holds 0x%lx, expected 0x%lx, the nid is at 0x%x%s",
               c->name, c->off, (long)now, (long)want, c->nid ? process_import_find(c->nid) : 0,
               unread ? " (can't be read)" : "");
      leave_version("the game's controller import is not as expected: another mod? "
                    "QSSR stays off");
    }
    wait(500);
    place.base = process_base();
    uint64_t want = place.base ? process_function(c->library, c->nid) : 0;
    if (!want || process_data.read(place.base + c->off, &now, 8) || now != want) {
      good = 0;
      continue;
    }
    good = place.base == base ? good + 1 : 1;
    base = place.base;
  }
}

/* ---- is everything as it should be? ---- */

static const char *check_sdk(void) {
  if (program_sdk(&place, controller()->off, sdk))
    return "the game does not say which SDK it was made with. QSSR stays off";
  log_note("the game's SDK words: %08x %08x", sdk[0], sdk[1]);
  return 0;
}

static const char *check_hooks(void) {
  for (int i = 0; i < game->nhooks; i++) {
    const qb_hook *h = &game->hooks[i];
    if (h->nid && !process_import_is(h->off, h->nid)) {
      log_note("%s is not at 0x%x", h->name, h->off);
      return "another version of the game than the one this knows. QSSR stays off";
    }
    if (!h->library) {
      stock[i] = real[i] = place.base + h->stock_off;
      continue;
    }
    uint64_t function = process_function(h->library, h->nid);
    int kind = program_import(&place, h, function, &stock[i]);
    /* a stub that links itself would take our hook out */
    real[i] = kind == IMPORT_NOT_LINKED && function ? function : stock[i];
    if (kind == IMPORT_NOT_LINKED || kind == IMPORT_BACKPORT)
      log_note("%s: %s, at 0x%lx in the program", h->name,
               kind == IMPORT_BACKPORT ? "a backport's own function" : "not linked yet",
               (long)(stock[i] - place.base));
  }
  return hooks_check(game, &place, stock);
}

static const char *check_code(void) {
  for (int i = 0; i < game->nchecks; i++) {
    const qb_check *c = &game->checks[i];
    uint8_t now[sizeof c->bytes];
    if (read_surely(&process_code, place.base + c->off, now, sizeof now))
      return "the game's code can't be read. QSSR stays off";
    if (memcmp(now, c->bytes, sizeof now)) {
      log_note("the code at 0x%x is another", c->off);
      return "another version of the game than the one this knows. QSSR stays off";
    }
  }
  return 0;
}

static uint64_t kernel(const char *nid) {
  return process_function(QB_KERNEL, nid);
}

static const char *find_functions(functions *f) {
  *f = (functions){
      .thread = {.create = kernel(FN_THREAD_CREATE),
                 .detach = kernel(FN_THREAD_DETACH),
                 .usleep = kernel(FN_USLEEP),
                 .attr_init = kernel(FN_ATTR_INIT),
                 .attr_stack = kernel(FN_ATTR_STACK),
                 .attr_end = kernel(FN_ATTR_END)},
      .direct_size = kernel(FN_DIRECT_SIZE),
      .load = kernel(FN_LOAD),
      .available = kernel(FN_AVAILABLE),
      .allocate = kernel(FN_ALLOCATE),
      .query = kernel(FN_QUERY),
      .agc = process_library(AGC_LIBRARY),
      .agc_init = process_function(AGC_LIBRARY, AGC_INIT),
  };
  const uint64_t *all = (const uint64_t *)f;
  for (unsigned i = 0; i < sizeof *f / 8; i++)
    if (!all[i])
      return "a system function was not found. QSSR stays off";
  const char *why = agc_find(&process_code, f->agc, f->agc_init, &agc_places);
  log_note("sceAgcInit at 0x%lx, its version at 0x%x, code ends at 0x%x",
           (long)(f->agc_init - f->agc), agc_places.version, agc_places.code_end);
  return why;
}

static void check_all(functions *f) {
  process_facts facts;
  const char *why;
  int is_certain; /* that it lacks something, not only that it could not be read */
  if (process_look(&facts) || facts.base != place.base)
    leave_alone("the game's list of libraries can't be read. QSSR stays off");
  if (facts.imports != game->imports)
    leave_version("another version of the game than the one this knows. QSSR stays off");
  if (facts.has_our_qssr)
    leave_alone("QSSR is in this game already. For a fresh start, close it and open it again");
  if (facts.has_own_qssr)
    leave_alone("this game brings its own QSSR: nothing to do");
  if (!facts.has_libraries)
    leave_alone("the game lacks a library QSSR needs. QSSR stays off");
  if (unsuited == game) { /* this start was not prepared, whatever we find */
    why = firmware_suits_game(&stand_ins, &is_certain);
    if (!why)
      unsuited = 0;
    leave_alone(why ? why : "this game has what QSSR needs now: close it and open it again");
  }
  if ((why = check_sdk()))
    leave_version(why);
  if ((why = check_hooks()) || (why = check_code()))
    leave_after_version_look(why, 1);
  if ((why = firmware_suits_game(&stand_ins, &is_certain))) {
    if (is_certain && process_alive() == 1 && undo_early())
      tell(
          "this start was prepared for QSSR. To play without it, close the game and open it again");
    if (is_certain && game->early)
      unsuited = game;
    leave_alone(why);
  }
  if ((why = find_functions(f)))
    leave_alone(why);
  if (!spare_is_free(&process_data, place.base + game->spare_off))
    leave_alone("the place for our starter is in use: another mod? QSSR stays off");
  if (session_stage < 2)
    return;
  if (!facts.system_folder[0] || strchr(facts.system_folder, '/') ||
      mount_find(title, facts.system_folder))
    leave_alone("the game's own folder was not found. QSSR stays off");
  if ((why = store_build(game, sdk, stand_ins, &library_folder)))
    leave_alone(why);
}

/* ---- getting in ---- */

static void open_spare(uint64_t spare) {
  int p = -1;
  /* a look at the map can miss while the game changes it */
  for (int i = 0; i < 100 && p < 0; i++) {
    p = process_protection(spare, QB_SPARE_LEN);
    if (p < 0)
      wait(5);
  }
  say("spare place at %lx, protection 0x%x", (long)spare, p);
  if (p < 0 || (p & 3) != 3)
    leave_alone("the place for our starter is not writable. QSSR stays off");
  if (!game->early && marker_set(game->name))
    leave_alone("the run marker can't be written: is there free space?");
  for (int i = 0; process_protection(spare, QB_SPARE_LEN) != (p | 4); i++) {
    if (i == 100)
      end_badly("the place for our starter could not be made executable: close the game");
    process_make_executable(spare, QB_SPARE_LEN);
    wait(5);
  }
}

/* Two threads: one in the way the game starts its own, then from it one with a stack we know.
 * Returns the direct memory's size. */
static uint64_t start_threads(uint64_t spare, const functions *f) {
  const uint64_t first = spare + SPARE_FIRST, second = spare + SPARE_SECOND;
  const char *why;
  uint64_t size = 0;
  open_spare(spare);
  thread_result r = thread_first(&process_data, wait, spare, place.base + controller()->off,
                                 stock[game->nhooks - 1], &f->thread, 120, &why);
  if (r) {
    say("first thread: %s", why);
    if (r == THREAD_NOT_STARTED)
      leave_alone("QSSR did not get into the game and stays off. To try again, close the game and "
                  "open it");
    if (r != THREAD_NOT_BACK)
      thread_end(&process_data, wait, first);
    end_badly(r == THREAD_NOT_BACK ? "the game could not be put back: close it now"
                                   : "QSSR did not get into the game: close the game");
  }
  r = thread_call(&process_data, wait, first, f->direct_size, (uint64_t[6]){0}, 5000, &size);
  say("first thread runs; direct memory %ld MB", (long)(size >> 20));
  if (!r && size)
    r = thread_second(&process_data, wait, spare, &f->thread, THREAD_STACK, &why);
  else
    why = "a harmless call failed", r = r ? r : THREAD_FAILED;
  if (r == THREAD_STUCK)
    end_badly("a harmless call did not come back: close the game now");
  if (thread_end(&process_data, wait, first))
    end_badly("a thread of ours did not end: close the game");
  if (r) {
    say("second thread: %s", why);
    thread_end(&process_data, wait, second);
    end_badly("QSSR did not get into the game: close the game");
  }
  long stack = process_stack_left(thread_stack(&process_data, second));
  say("second thread runs, %ld KB of stack", stack >> 10);
  if (stack < LOAD_STACK + SET_UP_STACK) {
    thread_end(&process_data, wait, second);
    end_badly("too little stack to load QSSR: close the game");
  }
  return size;
}

/* From here on our thread waits in the game: end it first. */
static _Noreturn void give_up(uint64_t box, const char *what) {
  thread_end(&process_data, wait, box);
  end_badly(what);
}

static const char *check_library(uint32_t handle, int started) {
  static const struct {
    const char *nid;
    uint32_t off;
  } exports[] = {{"P8Nv6GNg6Ik", 0xe0},  {"qK6Ll0jePDs", 0xd0},  {"xzuzGRZyEtc", 0xf0},
                 {"gSu+8EdfrVI", 0x100}, {"TYJO30eBgDU", 0x120}, {"+f2lu7RLR8w", 0x110},
                 {"uRTsFXYzZDM", 0x150}};
  uint64_t at = process_module(handle);
  say("QSSR is at %lx, its start answered 0x%x", (long)at, started);
  if (!at || started)
    return "QSSR was loaded but did not start: close the game";
  for (unsigned i = 0; i < sizeof exports / sizeof *exports; i++)
    if (process_module_function(handle, exports[i].nid) != at + exports[i].off)
      return "QSSR was loaded but is not as expected: close the game";
  return 0;
}

static uint64_t load_library(uint64_t spare, const functions *f) {
  const uint64_t box = spare + SPARE_SECOND, data = spare + SPARE_DATA;
  struct {
    char path[SPARE_PATH_LEN];
    int32_t started;
  } text = {LOAD_PATH, -1};
  uint64_t handle = 0;
  if (write_surely(&process_data, data, &text, sizeof text))
    give_up(box, "the library's path can't be written: close the game");
  if (mount_show(library_folder, SHOWN_AS)) {
    int left = mount_remove();
    give_up(box, left ? "a folder is left in the game: close the game"
                      : "the library could not be shown to the game: close the game");
  }
  uint64_t args[6] = {data, 0, 0, 0, 0, data + SPARE_PATH_LEN};
  thread_result r = thread_call(&process_data, wait, box, f->load, args, 60000, &handle);
  int unread = read_surely(&process_data, data, &text, sizeof text);
  say("loading: %d, handle 0x%x", r, (uint32_t)handle);
  if (mount_remove())
    end_badly("a folder is left in the game: close the game");
  if (r)
    end_badly("loading QSSR did not come back: close the game now");
  if ((int32_t)handle <= 0)
    give_up(box, "the game refused the library: close the game");
  const char *why = check_library((uint32_t)handle, unread ? -1 : text.started);
  if (why)
    give_up(box, why);
  return process_module((uint32_t)handle);
}

/* ---- the state ---- */

static uint32_t count_sizes(void) {
  uint32_t n = 0;
  while (n < QB_MAX_SIZES && game->sizes[n])
    n++;
  return n;
}
/* which of the game's sizes was chosen; the usual one if it is not in the list (any more) */
static uint32_t chosen_size(void) {
  uint32_t n = count_sizes();
  for (uint32_t i = 0; i < n; i++)
    if (game->sizes[i] == chosen.size)
      return i;
  return 0;
}

typedef union {
  qb_state common;
  uint8_t all[QSSR_STATE_ROOM];
} state_block;

static int read_state(state_block *s) {
  memset(s, 0xff, sizeof *s);
  return process_data.read(place.state, s, game->state_len) ||
         s->common.version != QB_STATE_VERSION;
}

static const char *write_state(uint64_t library, const functions *f, uint64_t direct_memory) {
  static state_block s, now;
  uint64_t slot = 1;
  if (game->state_len > sizeof s ||
      read_surely(&process_data, library + QSSR_STATE, &now, sizeof now))
    return "the place for our state can't be read";
  for (unsigned i = 0; i < sizeof now; i++)
    if (now.all[i])
      return "the place for our state is in use";
  if (read_surely(&process_data, library + QSSR_STATE_SLOT, &slot, 8) || slot)
    return "the place for our state's address is in use";
  memset(&s, 0, sizeof s);
  chosen = settings_load(game->title);
  save_again = 0;
  told_unsaved = 0;
  s.common = (qb_state){
      .version = QB_STATE_VERSION,
      .len = game->state_len,
      .game = (uint8_t *)place.base,
      .agc = (uint8_t *)f->agc,
      .agc_places = agc_places,
      .direct_memory = direct_memory,
      .allocate = (void *)f->allocate,
      .query = (void *)f->query,
      .available = (void *)f->available,
      .last_step = session_stage >= 4   ? QB_READY
                   : session_stage == 3 ? QB_QSSR_READY
                                        : QB_NEW,
      .start_on = session_stage >= 5 && (chosen.on >= 0 ? chosen.on : !game->starts_off),
      .sharpness = chosen.sharpness >= 0 ? (uint32_t)chosen.sharpness : game->sharpness,
      .no_buttons = chosen.buttons == 0,
      .size = chosen_size(),
      .sizes = count_sizes(),
  };
  game->fill_state(&s, real);
  place.state = library + QSSR_STATE;
  if (write_surely(&process_data, place.state, &s, game->state_len) ||
      write_surely(&process_data, library + QSSR_STATE_SLOT, &place.state, 8))
    return "our state can't be written";
  return 0;
}

/* A text of our code in the game */
static const char *text_at(const char *at) {
  static char text[96];
  uint64_t a = (uint64_t)at, library = place.state - QSSR_STATE;
  memset(text, 0, sizeof text);
  if (!a)
    return "none";
  if (a < library || a >= library + QSSR_RODATA_ROOM_END ||
      process_data.read(a, text, sizeof text - 1))
    return "(can't be read)";
  return text;
}

/* ---- the set-up on our thread, for games that want it there ---- */

static void set_up(uint64_t box, uint64_t library) {
  static state_block s;
  uint32_t step = ~0u;
  for (uint64_t until = now_ms() + 3600000; now_ms() < until;) {
    uint64_t answer = 0;
    if (thread_call(&process_data, wait, box, library + game->setup_off, (uint64_t[6]){0}, 30000,
                    &answer))
      end_badly("QSSR's set-up did not come back: close the game now");
    if (read_state(&s))
      give_up(box, "our state can't be read: close the game");
    if (s.common.step != step) {
      step = s.common.step;
      say("set-up step %u, code %u, %ld MB free", step, s.common.error,
          (long)(s.common.free_memory >> 20));
    }
    if ((int)answer == QB_DONE)
      return;
    if ((int)answer != QB_AGAIN) {
      say("set-up: %s, code 0x%x", text_at(s.common.why), s.common.error);
      give_up(box, "QSSR could not be set up: close the game. The log says why");
    }
    wait(step == QB_NEW ? 250 : 5);
  }
  give_up(box, "the game's graphics were never as expected: close the game");
}

/* ---- while the game runs ---- */

static void report(const qb_state *s) {
  static const char *const names[QB_IMAGES] = {"output", "colour", "motion", "depth"};
  say("  step %u, want %u, frames %u, refused %u, controller reads %u, pictures %u, size %ux%u",
      s->step, s->want, s->frames, s->refused, s->pad_reads, s->pictures, s->width, s->height);
  say("  last refusal: %s, code 0x%x", text_at(s->refusal), s->code);
  for (int i = 0; i < QB_IMAGES; i++) {
    const uint32_t *d = s->images[i];
    say("  %s: %08x %08x %08x %08x %08x %08x %08x %08x", names[i], d[0], d[1], d[2], d[3], d[4],
        d[5], d[6], d[7]);
  }
}

typedef struct {
  qb_state then; /* at the last look */
  uint64_t from, since;
  uint32_t frames, pictures, frames_at_read;
  uint64_t shown_since;
  uint32_t shown_frames, shown_pictures;
  int was_drawing;
  uint32_t saved_presses, saved_sharpness_presses, saved_size_presses;
  int is_on, told_size, told_hooks, told_controller, told_wait;
} watcher;

static void watch_step(watcher *w, const qb_state *s) {
  if (s->step == w->then.step)
    return;
  say("step %u, %ld MB free", s->step, (long)(s->free_memory >> 20));
  if (s->step == QB_READY)
    tell(s->no_buttons
             ? s->start_on ? "ready" : "ready, QSSR is off. Its settings page switches it on"
         : s->start_on
             ? "ready. L3 + D-pad Left switches QSSR off and on, Up and Down its sharpness"
             : "ready, QSSR is off. Hold L3 and press D-pad Left");
  if (s->step == QB_FAILED) {
    say("given up: %s, code 0x%x", text_at(s->why), s->error);
    report(s);
    tell("QSSR stays off: %s", text_at(s->why));
  }
}

static int has_same(qb_settings a, qb_settings b) {
  return a.on == b.on && a.sharpness == b.sharpness && a.size == b.size && a.buttons == b.buttons;
}
static int save_choice(void) {
  int bad = settings_save(game->title, game->name, chosen);
  save_again = bad ? now_ms() + 5000 : 0;
  if (bad && !told_unsaved) {
    told_unsaved = 1;
    tell("your QSSR settings could not be saved yet. They work until you close the game");
  }
  if (!bad)
    say("the player's choice: QSSR %d, sharpness %d, size %d, buttons %d", chosen.on,
        chosen.sharpness, chosen.size, chosen.buttons);
  return bad;
}

/* what the settings page asks of the game that runs */
static struct {
  qb_settings fresh, sent; /* not in the game yet; there, but not taken by our code yet */
  uint32_t n, word;
} wish;

/* Kept once the player has let the buttons be for a look: a press is counted a moment before it
 * works, and several in a row are one choice. That QSSR went off by itself is no choice. */
static void keep_choice(watcher *w, const qb_state *s) {
  int button = s->presses != w->saved_presses,
      steps = s->sharpness_presses != w->saved_sharpness_presses;
  int size = s->size_presses != w->saved_size_presses;
  if (save_again && now_ms() >= save_again)
    save_choice();
  if ((!button && !steps && !size) || s->presses != w->then.presses ||
      s->size_presses != w->then.size_presses || s->sharpness_presses != w->then.sharpness_presses)
    return;
  w->saved_presses = s->presses;
  w->saved_sharpness_presses = s->sharpness_presses;
  w->saved_size_presses = s->size_presses;
  qb_settings before = chosen;
  if (button && !s->tripped && s->step == QB_READY)
    chosen.on = s->want != 0;
  if (steps && s->sharpness <= QB_SHARPEST)
    chosen.sharpness = (int)s->sharpness;
  if (size && s->size < count_sizes())
    chosen.size = game->sizes[s->size];
  if (wish.word && s->served == wish.word)
    wish.sent = QB_NOT_CHOSEN;
  /* what the page asked for since, and our code will still do */
  chosen = settings_merge(settings_merge(chosen, wish.sent), wish.fresh);
  if (!has_same(chosen, before))
    save_choice();
}

/* ---- the settings page's wishes for the game that runs ---- */

static uint32_t size_number(int lines) { /* one more than its place in the list; 0: not chosen */
  uint32_t n = count_sizes();
  for (uint32_t i = 0; i < n; i++)
    if (game->sizes[i] == lines)
      return i + 1;
  return 0;
}
static menu_live live; /* what the page shows */

/* for menu.c, from within idle() */
static int change(qb_settings s) {
  chosen = settings_merge(chosen, s);
  wish.fresh = settings_merge(wish.fresh, s);
  live.chosen = chosen;
  live.waits = 1;
  return save_choice();
}
/* Our code in the game does it at its next controller read. Until then it is written again, should
 * a write have failed. */
static void send_wishes(const qb_state *s) {
  if (wish.word && s->served == wish.word)
    wish.sent = QB_NOT_CHOSEN;
  if (!has_same(wish.fresh, QB_NOT_CHOSEN)) {
    qb_settings all = wish.sent = settings_merge(wish.sent, wish.fresh);
    wish.fresh = QB_NOT_CHOSEN;
    wish.n = wish.n % 0xffff + 1;
    wish.word =
        QB_REQUEST(wish.n, all.on + 1, all.buttons + 1, all.sharpness + 1, size_number(all.size));
  }
  uint64_t whole = (uint64_t)~wish.word << 32 | wish.word;
  if (wish.word && s->request != whole)
    write_surely(&process_data, place.state + offsetof(qb_state, request), &whole, 8);
}

/* what the page shows of this game */
static void show(watcher *w, const qb_state *s) {
  uint64_t now = now_ms(), ms = now - w->shown_since;
  if (ms >= 1000) {
    uint32_t n = s->drawing && !game->counts_pictures ? s->frames - w->shown_frames
                                                      : s->pictures - w->shown_pictures;
    int known = game->counts_pictures || (s->drawing && w->was_drawing);
    live.rate = known && ms < 3000 ? (int)((n * 1000ull + ms / 2) / ms) : -1;
    w->shown_since = now;
    w->shown_frames = s->frames;
    w->shown_pictures = s->pictures;
    w->was_drawing = s->drawing != 0;
  }
  live.game = game;
  live.title = title;
  live.chosen = chosen;
  live.state = &w->then; /* not `s`: that is overwritten while it is read */
  live.waits = !has_same(wish.fresh, QB_NOT_CHOSEN) || !has_same(wish.sent, QB_NOT_CHOSEN);
  menu_game(&live, change);
}

/* the game runs as it is, at its own size: by the last picture, not by the size wanted */
static int is_stock(const qb_state *s) {
  return game->stock_size && s->height == game->stock_size;
}
static int is_size_stuck(const qb_state *s) {
  return game->most_size_changes && s->size_changes >= game->most_size_changes;
}
static void tell_size(const qb_state *s) {
  unsigned lines = game->sizes[s->size];
  if (is_size_stuck(s) && lines != s->height)
    tell("%up counts from the next start: %s can't change its size any more", lines, game->name);
  else if (lines == game->stock_size)
    tell("%up: the game as it is, without QSSR", lines);
  else
    tell("drawing size: %up", lines);
}

static void watch_switch(watcher *w, const qb_state *s) {
  if (s->sharpness_presses != w->then.sharpness_presses && s->sharpness <= QB_SHARPEST) {
    if (s->sharpness)
      tell("QSSR sharpness %u %%", s->sharpness * 100 / QB_SHARPEST);
    else
      tell("QSSR sharpness off");
  }
  if (s->size_presses != w->then.size_presses && s->size < count_sizes())
    tell_size(s);
  if (s->presses != w->then.presses) {
    say("button: want %u", s->want);
    if (is_stock(s))
      tell("QSSR %s, but not at this size%s", s->want ? "on" : "off",
           is_size_stuck(s) ? ": open the game again for another" : "");
  }
  if (is_stock(s)) {
    w->is_on = 0;
  } else if (s->want && s->drawing && !w->is_on) {
    w->is_on = 1;
    report(s);
    tell("QSSR ON");
    if (firmware_asks())
      tell("firmware %s is new to QSSR Bridge. Does the picture look right? Please report it on "
           "the settings page",
           firmware_look()->version);
  } else if (!s->want && w->is_on) {
    w->is_on = 0;
    if (!s->tripped && s->step == QB_READY)
      tell("QSSR off");
  }
  if (s->tripped && !w->then.tripped) {
    report(s);
    tell("QSSR refused several frames and went off. Is the game in the right mode? "
         "Switch it on to try again");
  }
}

static void watch_rate(watcher *w, const qb_state *s) {
  uint64_t now = now_ms(), ms = now - w->since;
  /* later only once a minute: this may run for days */
  if (ms < (now - w->from < 300000 ? 5000 : 60000) && s->drawing == w->then.drawing)
    return;
  if (ms && s->pictures != w->pictures)
    say("%s: %ld pictures a second, %u by QSSR, %u refused, its last was drawn at %ux%u",
        w->then.drawing ? "QSSR" : "own",
        (long)(((uint64_t)(s->pictures - w->pictures) * 1000 + ms / 2) / ms), s->frames - w->frames,
        s->refused, s->width, s->height);
  w->since = now;
  w->pictures = s->pictures;
  w->frames = s->frames;
}

/* `frames` and not `pictures`, which some games work out from the controller reads */
static void watch_oddities(watcher *w, const qb_state *s) {
  if (s->pad_reads != w->then.pad_reads)
    w->frames_at_read = s->frames;
  else if (s->frames - w->frames_at_read > 300 && !w->told_controller) {
    w->told_controller = 1;
    tell("QSSR's buttons and page no longer work in this game: another mod took the controller");
  }
  if (s->other_size > 600 && !w->told_size) {
    w->told_size = 1;
    report(s);
    tell("QSSR waits: the game's graphics mode or picture size does not suit it");
  } else if (!s->other_size) {
    w->told_size = 0;
  }
}

static _Noreturn void watch(uint64_t library, int connected) {
  static state_block s;
  static watcher w;
  uint64_t from = now_ms();
  int unread = 0;
  memset(&w, 0, sizeof w);
  memset(&wish, 0, sizeof wish);
  wish.fresh = wish.sent = QB_NOT_CHOSEN;
  w.from = w.since = from;
  show(&w, &w.then); /* the first idle() may already bring a change, asked for during the start */
  for (unsigned i = 1;; i++) {
    idle(100);
    if (connected && i % 10 == 0 && hooks_look_after(game, &place, stock, real, library) &&
        !w.told_hooks) {
      w.told_hooks = 1;
      tell("a place in the game was taken by something else: close the game. The log says which");
    }
    if (read_state(&s)) {
      if (++unread == 50)
        end_badly("our state can't be read any more: close the game");
      continue;
    }
    unread = 0;
    if (game->tick)
      game->tick(&place, &s, process_stack_left);
    watch_step(&w, &s.common);
    watch_switch(&w, &s.common);
    keep_choice(&w, &s.common);
    send_wishes(&s.common);
    show(&w, &s.common);
    watch_rate(&w, &s.common);
    if (connected)
      watch_oddities(&w, &s.common);
    if (session_stage >= 4 && !w.is_on && !w.told_wait && now_ms() - from > 30000) {
      w.told_wait = 1;
      if (s.common.step < QB_READY) {
        uint64_t agc = process_library(AGC_LIBRARY);
        uint32_t version = 0, second = 0;
        uint8_t ready = 0, fresh = 0;
        uint64_t list = 0;
        read_surely(&process_data, agc + agc_places.version, &version, 4);
        read_surely(&process_data, agc + agc_places.second, &second, 4);
        read_surely(&process_data, agc + agc_places.ready, &ready, 1);
        read_surely(&process_data, agc + agc_places.fresh, &fresh, 1);
        read_surely(&process_data, agc + agc_places.list, &list, 8);
        log_note("QSSR is still getting ready: step %u, error 0x%x (%s, %s, field %u)",
                 s.common.step, s.common.error,
                 s.common.error & 2 ? "libSceAgc fits" : "libSceAgc does not fit",
                 s.common.error & 1 ? "the game is ready" : "the game is not ready",
                 s.common.error >> 2);
        log_note("libSceAgc state: version %u, second %u, ready %u, fresh %u, list %lx", version,
                 second, ready, fresh, (long)list);
      }
      if ((s.common.want && !is_stock(&s.common)) || s.common.step < QB_READY)
        tell("QSSR is still waiting for the game: load your save");
    }
    w.then = s.common;
  }
}

static _Noreturn void only_wait(const char *what) {
  tell("%s", what);
  for (;;)
    idle(1000);
}

/* ---- all of it ---- */

static void connect_hooks(uint64_t library) {
  int left = 0;
  const char *why = check_hooks(); /* anew: the game may have linked one since */
  if (!why)
    why = hooks_install(game, &place, stock, library, &left);
  if (!why)
    return;
  say("connecting: %s", why);
  end_badly(left ? "the game could not be put back: close it now"
                 : "QSSR could not be connected: close the game");
}

_Noreturn void session_run(void) {
  functions f;
  place = (qb_place){.data = &process_data, .code = &process_code};
  menu_game(0, 0);
  if (!firmware_allows()) {
    firmware_wait();
    (void)store_changed();
    for (const char *why; (why = store_check());) {
      tell("%s. No need to send this again", why);
      while (!store_changed()) /* the page stays, for the report */
        web_wait(2000);
      web_wait(5000); /* it may still be on its way */
    }
    left_alone = 1; /* the game it was seen in started without us */
  }
  /* a game that was refused is not looked at twice */
  while (left_alone && process_alive())
    web_wait(500);
  left_alone = 0;
  unsure = 0;
  game = 0;
  choose_game();
  /* who the notes below are about, also when the game is refused later */
  new_version_begin();
  log_note("%s %s", game->name, title);
  menu_seen(game->name, title);
  do_early();
  say("%s (%s)", game->name, title); /* after it: writing the log takes time */
  if (session_stage == 0)
    only_wait("stage 0: play a little, open the menu, change area");
  choose_version();
  log_note("comparison profile: %s", game->version);
  wait_for_imports();
  check_all(&f);

  const uint64_t spare = place.base + game->spare_off, box = spare + SPARE_SECOND;
  uint64_t direct_memory = start_threads(spare, &f);
  if (session_stage == 1) {
    if (thread_end(&process_data, wait, box))
      end_badly("a thread of ours did not end: close the game");
    only_wait("stage 1: play a little, open the menu, change area");
  }

  uint64_t library = load_library(spare, &f);
  const char *why = write_state(library, &f, direct_memory);
  if (why) {
    say("state: %s", why);
    give_up(box, "QSSR is loaded but can't be set up: close the game");
  }
  int sets_itself_up = !game->setup_off;
  if (!sets_itself_up && session_stage >= 3)
    set_up(box, library);
  if (thread_end(&process_data, wait, box))
    end_badly("a thread of ours did not end: close the game");
  int connected = sets_itself_up || session_stage >= 4;
  if (connected)
    connect_hooks(library);
  say("%s: program %lx, QSSR %lx", connected ? "connected" : "not connected", (long)place.base,
      (long)library);
  if (session_stage < 4)
    tell("stage %d: play a little, open the menu, change area", session_stage);
  watch(library, connected);
}
