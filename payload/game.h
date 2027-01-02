/* What the payload knows about one version of one game. Each games/<name>/game.c fills in one of
 * these. See docs/ADD-A-GAME.md. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../agent/qb_agent.h"
#include "../core/library_build.h"
#include "memory.h"
#include "search.h"
#include <stdint.h>

/* tests/games.c refuses a description that goes past these */
enum {
  QB_MAX_GAMES = 64,
  QB_MAX_HOOKS = 24,
  QB_MAX_SIZES = 4,
  QB_MAX_TITLES = 4,
  QB_STAGE_ALL = 5
};

/* A pointer in the game that will lead to our agent. It is changed only if it holds what is said
 * here. */
typedef struct {
  const char *name; /* for the log */
  uint32_t off;     /* where the pointer is, from the program's start */
  const char *nid;  /* an import slot: the name the program's own list must give it. 0: not one */
  const char *library; /* it holds this library's function `nid` (QB_KERNEL for the kernel's), or
                        what program_import() says is as good */
  uint32_t stock_off;  /* library == 0: it holds this place in the program */
  uint32_t agent_off;  /* our function (AT_... from the built agent) */
  int may_answer_0;    /* a backport may have put its own function here instead */
} qb_hook;
#define QB_KERNEL "libkernel.sprx"

/* Eight bytes that the program must have at this place, from its start */
typedef struct {
  uint32_t off;
  uint8_t bytes[8];
} qb_check;

typedef struct {
  const qb_memory *data; /* the game's data */
  const qb_memory *code; /* its code, which only the physical view can reach */
  uint64_t base;         /* the program's start */
  uint64_t state;        /* our state block (0 before the library is in) */
} qb_place;

/* what `early` answers */
enum {
  QB_EARLY_DONE,
  QB_EARLY_AGAIN,    /* the game is not that far yet */
  QB_EARLY_TOO_LATE, /* the game was already past it */
  QB_EARLY_FAILED,
};

typedef struct {
  const char *name;
  const char *title; /* title id: of the one it was tried with, and the name of its settings */
  /* Optional. The same game's in other regions. It is still compared with everything here before
   * QSSR goes in, so one that turns out to be another program is left alone. Only what `early`
   * changes is compared by itself, place by place. */
  const char *other_titles[QB_MAX_TITLES + 1];
  const char *version; /* for messages */
  /* Optional, made by tools/marks.py. What to look for in a version of this game that nobody has
   * added yet: see payload/new_version.h. */
  const qb_marks *marks;
  /* How many functions the program imports. This tells versions apart, so no two versions of a game
   * may have the same number, and a game with several can't have an `early` step. */
  uint32_t imports;
  uint32_t spare_off; /* QB_SPARE_LEN unused, zero, writable bytes in one 16 KB page */
  qb_image image;     /* the agent */
  uint32_t state_len;
  const qb_hook *hooks; /* the controller read is the last one */
  int nhooks;
  /* Optional. Compared before anything is written, for code that no hook proves: functions the
   * agent calls, places it answers to. */
  const qb_check *checks;
  int nchecks;
  /* The agent function that does QSSR's set-up, called on a thread of ours before the hooks go in.
   * 0: the agent does it itself, at the game's controller reads, after the hooks went in. */
  uint32_t setup_off;
  /* 1: QSSR waits for the button. For a game where it was found to be no gain. */
  int starts_off;
  /* QSSR's own sharpening at the start, in tenths: 0 (none) to 10. The player's own choice is
   * kept: payload/settings.h. */
  uint32_t sharpness;
  /* The drawing sizes the player can choose from, in lines, the usual one first; 0 ends the list.
   * Empty: no choice. The agent finds the number of the one wanted in qb.size. */
  uint16_t sizes[QB_MAX_SIZES + 1];
  /* Optional. The one of them at which the game runs as without us: no QSSR. */
  uint16_t stock_size;
  /* Optional. So often the size can change before the game has to be opened again; the agent counts
   * in qb.size_changes. 0: as often as you like. */
  uint32_t most_size_changes;
  /* 1: qb.pictures is a true count of the game's pictures, and not worked out from anything else.
   * The settings page then shows the frame rate also while QSSR is off. */
  int counts_pictures;
  /* Puts the hooked functions' real addresses into the state. `real` is in the order of `hooks`. */
  void (*fill_state)(void *state, const uint64_t *real);
  /* Optional. Work that must be done while the game starts; called every 20 ms from its first
   * moment. Only for what QSSR cannot run without. */
  int (*early)(const qb_place *game);
  /* Optional. QSSR stays off after `early` ran: puts back what must not stay. 1 = it did, and the
   * game should be opened again. */
  int (*undo)(const qb_place *game);
  /* Optional. Called ten times a second while the game runs. */
  void (*tick)(const qb_place *game, const void *state, long (*stack_left)(uint64_t at));
} qb_game;

extern const qb_game *const qb_games[]; /* ends with 0; tools/list_games.py makes the list */
