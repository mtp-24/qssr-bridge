/* For games that call Sony's PSSR 1 library: we answer those calls, and look after the game's own
 * switch between its upscaler and that one. A game's agent.c includes this and writes what is
 * at the end; the build then adds pssr1.c by itself.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "qb_agent.h"

typedef struct {
  qb_state common; /* must be first */
  int (*is_pro)(void);
  int (*load_module)(uint32_t id);
  volatile uint32_t starting; /* 1 while the game's upscaler start-up runs */
  volatile uint32_t on;       /* our answers count: before that every frame is refused */
  volatile uint32_t now;      /* the game's setting is on PSSR */
  volatile uint32_t rest;     /* controller reads that must pass after flipped_at */
  volatile uint32_t flipped_at, changed, tries, stack;
  /* switching on: `pad_reads` when that began, and when the game's drawing size was last limited */
  volatile uint32_t prepared_at, limited_at;
  volatile uint32_t other_threads, other_tag; /* controller reads we stay out of */
  volatile uint32_t frames_seen, frame_at;    /* the newest frame, and `pad_reads` then */
  /* The last good frame's values at 0x64 and 0x68, for the log: the
   * pre-exposure is 300 * first / second. */
  volatile float exposure[2];
  volatile uint32_t resets; /* frames for which the game itself asked to forget the past */
} pssr1_state;

/* Offsets are from the program's start. */
typedef struct {
  uint32_t asks_pro;    /* where "is this a Pro?" returns to in the upscaler's start-up */
  uint32_t asks_module; /* and "load the PSSR library" */
  uint32_t thread_tag;  /* the game's own number for a thread is this far below the thread's block;
                         * its main thread is 2 */
  uint32_t second;      /* controller reads in about a second */
  uint32_t reads_per_picture;
  uint32_t memory; /* PSSR's memory as we tell the game, which reserves it: we need none, but a game
                    * may not take 0 for an answer */
  uint32_t keep_free; /* of the direct memory, for the game, after QSSR has its own; 0: 64 MB */
} pssr1_facts;

/* ---- each game writes these ---- */

extern __attribute__((visibility("hidden"))) const pssr1_facts pssr1_game;
/* the setting exists and is off, and nobody uses the upscaler */
int pssr1_game_is_ready(void);
/* runs the game's own start-up of the upscaler */
void pssr1_game_start(void);
int pssr1_game_is_up(void);
/* the game's setting: */
enum { PSSR1_GONE = -1, PSSR1_OFF, PSSR1_ON, PSSR1_ANOTHER };
int pssr1_game_setting(void);
int pssr1_game_set(int on); /* 0 = done */
/* Before it goes on, at each controller read: makes the game draw no larger than QSSR takes. 1 = it
 * had to change something: then the pictures begun before are waited for. If it does not go on
 * after all, pssr1_game_went_off is called. */
int pssr1_game_prepare(void);
/* The next two are for games where the setting changes others too; else they do nothing. */
void pssr1_game_went_off(void); /* the game switched PSSR off by itself */
int pssr1_game_hold(void);      /* at each controller read while on: has the game changed those? 0 =
                                 * all is as PSSR needs it */
