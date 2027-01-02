/* The settings page's server with a pretend game, for tests/web.py and for a look at the page in a
 * browser: build/tests/web [title]. SPDX-License-Identifier: GPL-3.0-or-later */
#include "../payload/firmware.h"
#include "../payload/log.h"
#include "../payload/menu.h"
#include "../payload/new_version.h"
#include "../payload/web.h"
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int sceKernelSendNotificationRequest(int device, void *n, size_t size, int blocking) {
  (void)device, (void)n, (void)size, (void)blocking;
  return 0;
}

/* argument 2 "lacks": a firmware that lacks something */
static firmware_facts firmware = {.version = "14.42"};
const firmware_facts *firmware_look(void) {
  return &firmware;
}
void firmware_again(void) {
  firmware.state = FIRMWARE_NEW;
}

/* argument 2 "newer": a version of the game that nobody has added yet */
static const char *newer = "";
const char *new_version_report(void) {
  return newer;
}

static qb_state state = {.step = QB_READY, .want = 1, .drawing = 1, .height = 1080, .width = 1920};
static menu_live live = {.state = &state, .rate = 41};

static int change(qb_settings s) {
  live.chosen = settings_merge(live.chosen, s);
  if (s.on >= 0)
    state.want = state.drawing = (uint32_t)s.on;
  if (s.size > 0)
    state.height = (uint32_t)s.size, state.size_changes++;
  return settings_save(live.game->title, live.game->name, live.chosen);
}

int main(int n, char **arg) {
  if (n == 2 && !strcmp(arg[1], "--titles")) {
    for (int i = 0; qb_games[i]; i++)
      puts(qb_games[i]->title);
    return 0;
  }
  signal(SIGPIPE, SIG_IGN);
  if (log_open())
    return 1;
  live.chosen = QB_NOT_CHOSEN;
  for (int i = 0; n > 1 && qb_games[i]; i++)
    if (!strcmp(qb_games[i]->title, arg[1]))
      live.game = qb_games[i], live.title = "PPSA00001";
  if (n > 2 && !strcmp(arg[2], "lacks"))
    firmware = (firmware_facts){FIRMWARE_FAILED, "4.03", "something is missing",
                                "line \"one\"\nmissing: +R3\\/<b>\nlast"};
  else if (n > 2 && !strcmp(arg[2], "full")) {
    static char report[8000];
    memset(report, 'a', sizeof report - 1);
    memset(firmware.report, 'b', sizeof firmware.report - 1);
    newer = report;
    for (int i = 0; i < 16; i++)
      log_note("%0180d", i);
    live.game = 0;
  } else if (n > 2 && !strcmp(arg[2], "newer"))
    newer = "GTA 6 PPSA01547, version 01.003.001, 727 imports, compared with 01.002.001\n"
            "sure of 44 of 46 places\nEXECUTE 61f9980 2, LAST -\n",
    live.game = 0;
  else if (n >
           2) /* any other second word: QSSR could not be set up, with a change still on its way */
    state.step = QB_FAILED, live.waits = 1;
  menu_game(live.game ? &live : 0, change);
  tell("a \"message\" with <b>marks</b> and a \\");
  for (;;) { /* until whoever started it closes our input; a byte there is a game that starts */
    struct pollfd in = {.fd = 0, .events = POLLIN};
    char c;
    web_wait(50);
    if (poll(&in, 1, 0) > 0) {
      if (read(0, &c, 1) <= 0)
        return 0;
      sleep(6);
    }
  }
}
