/* The look at a version of a game that nobody has added yet, with a pretend game; and the reading
 * of the system's memory list. SPDX-License-Identifier: GPL-3.0-or-later */
#include "../payload/log.h"
#include "../payload/map.h"
#include "../payload/new_version.h"
#include "../payload/process.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { BASE = 0x400000, LEN = 0x30000, TABLE = 0x1000, PLACES = 3 };
static uint8_t code[LEN];
static uint8_t data[0x2000];
static uint32_t shift, imports, len, bad;
static int missing_base, is_unread, looks, stop_after;
static const char *version;
static char told[512];

/* ---- the console ---- */

void say(const char *format, ...) {
  (void)format;
}
void tell(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(told, sizeof told, format, args);
  va_end(args);
}
int process_look(process_facts *f) {
  *f = (process_facts){.base = BASE, .imports = imports};
  return 0;
}
int process_describe(char *to, size_t room) {
  snprintf(to, room, "%s", version);
  return 0;
}
uint64_t process_base(void) {
  return missing_base ? 0 : BASE;
}
uint32_t process_code_len(void) {
  looks++;
  return len;
}
uint32_t process_import_find(const char *nid) {
  return strcmp(nid, "pad") ? 0 : 0x77;
}
int process_read_code(uint64_t at, void *to, size_t n) {
  if (is_unread)
    return -1;
  uint32_t off = (uint32_t)(at - BASE);
  if (off < LEN)
    memcpy(to, code + off, n);
  else if (off >= 0x100000) /* the data, as the marks' places may be there */
    memcpy(to, data + (off - 0x100000), n);
  else
    return -1;
  return 0;
}
static int data_read(uint64_t at, void *to, size_t n) {
  memcpy(to, data + (at - BASE - 0x100000), n);
  return 0;
}
static int no_write(uint64_t at, const void *from, size_t n) {
  (void)at, (void)from, (void)n;
  printf("FAIL something was written\n");
  bad++;
  return -1;
}
const qb_memory process_data = {data_read, no_write}, process_code = {data_read, no_write};
static int go_on(void) {
  return !stop_after || --stop_after;
}

/* ---- the pretend game ---- */

static const char *const names[PLACES] = {"RUN", "TABLE", "OTHER"};
static const uint32_t known[PLACES] = {0x5000, 0x100000, 0x9000};
static qb_mark marks[6];
static const qb_marks to_find = {names, known, PLACES, marks, 6, 0, 0};
static const qb_hook hooks[] = {{.name = "run", .off = 0x100000 + 0x68, .stock_off = 0x5000},
                                {.name = "pad", .off = 1, .nid = "pad", .library = "x"}};
static const qb_game game = {.name = "Game",
                             .title = "PPSA1",
                             .version = "01.002",
                             .imports = 700,
                             .marks = &to_find,
                             .hooks = hooks,
                             .nhooks = 2};
static const qb_game newer = {
    .name = "Game", .title = "PPSA1", .version = "01.004", .imports = 720};
static const qb_game without = {
    .name = "Else", .title = "PPSA2", .version = "01.000", .imports = 5};
const qb_game *const qb_games[] = {&game, &newer, &without, 0};

static void check(int good, const char *what) {
  bad += !good;
  printf("%s new version: %s\n", good ? "ok  " : "FAIL", what);
}

/* everything `by` bytes further on: another version */
static void build(uint32_t by) {
  static const uint32_t from[6] = {0x5000, 0x5080, 0x7000, 0x7100, 0x9000, 0x9080};
  shift = by;
  uint64_t run = BASE + 0x5000 + by;
  for (uint32_t i = 0; i < LEN; i++) {
    uint32_t x = (i - by + 1) * 2654435761u;
    x = (x ^ x >> 15) * 0x85ebca6bu;
    code[i] = (uint8_t)(x >> 13);
  }
  for (int i = 2; i < 4; i++) { /* two uses of the table */
    uint32_t at = from[i] + by + 10, to = 0x100000 + by - at - 4;
    memcpy(code + at, &to, 4);
  }
  memset(data, 0, sizeof data);
  memcpy(data + by + 0x68, &run, 8);
  if (by)
    return;
  for (int i = 0; i < 6; i++) {
    qb_mark m = {.of = (uint8_t)(i / 2), .key_at = 20, .len = 40, .after = i / 2 == 1 ? 0 : -1};
    m.at = i / 2 == 1 ? 10 : i & 1 ? -0x80 : 0;
    m.mask = ((1ull << 40) - 1) & ~(i / 2 == 1 ? 0xfull << 10 : 0);
    m.hash = 0xcbf29ce484222325;
    for (int k = 0; k < 40; k++)
      if (m.mask >> k & 1)
        m.hash = (m.hash ^ code[from[i] + (uint32_t)k]) * 0x100000001b3;
    memcpy(&m.key, code + from[i] + 20, 4);
    marks[i] = m;
  }
}

static int look(const char *title) {
  told[0] = 0;
  looks = 0;
  return new_version_is(&game, title, 0) ? new_version_look(&game, title, go_on) : -1;
}

static void look_at_games(void) {
  imports = 700, version = "01.002.001", len = LEN;
  build(0);
  check(look("PPSA1") == -1 && !looks, "the one we know is not looked at");
  version = "not known";
  check(look("PPSA1") == -1, "nor if its version can't be read");
  imports = 720, version = "01.004.000";
  check(look("PPSA1") == -1, "nor another one we know");
  imports = 5, version = "01.000.000";
  check(!new_version_is(&without, "PPSA9", 0), "nor a game without marks");
  imports = 700;
  check(look("PPSA1") == 0 && looks == 1 && !*new_version_report() && strstr(told, "another mod"),
        "the same program under another number: no report");
  check(look("PPSA1") == 0 && !looks, "and not looked at twice");
  version = "01.002.001";
  check(look("PPSA9") == 0 && looks == 1 && !*new_version_report(), "the same from another region");
  build(0x40);
  imports = 710, version = "01.003.001", stop_after = 2;
  check(look("PPSA1") == 0 && !*new_version_report(), "closed during the look: no report");
  stop_after = 0, is_unread = 1;
  check(look("PPSA1") == 1 && strstr(new_version_report(), "not certain"), "nothing can be read");
  is_unread = 0;
  check(look("PPSA1") == 1 && looks == 1, "so the next start is looked at again");
  const char *r = new_version_report();
  check(strstr(r, "Game PPSA1, version 01.003.001, 710 imports, compared with 01.002\n") == r &&
            strstr(r, "sure of 3 of 3 places; 192 KB of code, 0 unread\n") &&
            strstr(r, "controller import: 77\ntable +68: right\n") &&
            strstr(r, "RUN 5040 2, TABLE 100040 2, OTHER 9040 2\n"),
        "all is found where it is now");
  check(look("PPSA1") == 1 && !looks && *new_version_report(), "then not again, the report stays");
  new_version_begin();
  check(!*new_version_report(), "a later game does not inherit the last report");
  check(look("PPSA1") == 1 && !looks && *new_version_report(), "the same build reuses its report");
  imports = 713;
  missing_base = 1;
  check(look("PPSA1") == 1 && strstr(r, "sure of 0 of 3") && strstr(r, "not certain"),
        "a missing base never reuses places from an earlier build");
  missing_base = 0;
  check(look("PPSA1") == 1 && looks && strstr(r, "sure of 3 of 3"), "retry after a missing base");
  data[shift + 0x68] ^= 1;
  code[0x9045] ^= 1;
  imports = 711;
  check(look("PPSA1") == 1 && strstr(r, "table +68: holds something else") &&
            strstr(r, "OTHER 9040 ~1") && strstr(r, "sure of 2 of 3"),
        "doubts are said");
  imports = 712, len = 0;
  for (int i = 0; i < 3; i++)
    check(look("PPSA1") == 1 && looks == 1 && strstr(r, "712 imports"), "no list of its memory");
  check(look("PPSA1") == 1 && !looks, "three tries are enough");
}

/* ---- the memory list ---- */

static uint8_t map[1024];
static size_t map_len;
static void entry(uint64_t low, uint64_t high, int protection, int size) {
  memcpy(map + map_len, &size, 4);
  memcpy(map + map_len + 8, &low, 8);
  memcpy(map + map_len + 16, &high, 8);
  memcpy(map + map_len + 56, &protection, 4);
  map_len += (size_t)size;
}
static void look_at_maps(void) {
  entry(0x1000, 0x4000, 3, 80);
  entry(0x400000, 0x500000, 4, 96); /* execute only, then split */
  entry(0x500000, 0x580000, 5, 80);
  entry(0x580000, 0x600000, 1, 80);
  entry(0x600000, 0x700000, 5, 80); /* behind a part that is no code */
  entry(0x800000, 0x810000, 3, 80);
  entry(0x810000, 0x820000, 7, 80);
  entry(0x830000, 0x840000, 3, 80);
  check(map_code_len(map, map_len, 0x400000) == 0x180000, "the code ends where it can't be run");
  check(!map_code_len(map, map_len, 0x300000), "no code there");
  check(map_room_below(map, map_len, 0x818000) == 0x18000 &&
            map_room_below(map, map_len, 0x820000) == 0x20000,
        "a stack across two parts");
  check(map_room_below(map, map_len, 0x831000) == 0x1000 &&
            !map_room_below(map, map_len, 0x825000) && !map_room_below(map, map_len, 0x450000) &&
            !map_room_below(map, map_len, 0x830000),
        "a gap ends it, and what can't be written is none");
  for (size_t n = 0; n < map_len; n++) /* a list that is cut short */
    map_code_len(map, n, 0x400000), map_room_below(map, n, 0x831000);
  memset(map, 0, 4);
  check(!map_code_len(map, map_len, 0x400000), "a list of nonsense ends at once");
}

int main(void) {
  look_at_games();
  look_at_maps();
  return bad != 0;
}
