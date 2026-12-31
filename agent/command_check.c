/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "command_check.h"
#include <string.h>

enum {
  OP_NOP = 0x10,
  OP_DISPATCH = 0x15,
  OP_WRITE_DATA = 0x37,
  OP_EVENT = 0x46,
  OP_SIGNAL = 0x49,
  OP_FLUSH = 0x58,
  OP_SET_REGISTERS_FROM_TABLE = 0x63,
  OP_SET_REGISTERS = 0x76,
  OP_MARKER = 0x79,
  OP_WAIT = 0x93,
  REG_PROGRAM_LO = 0x20c,
  REG_PROGRAM_HI = 0x20d,
  MAX_SIGNALS = 256,
  MAX_GROUPS = 4000000,
};

typedef struct {
  uint64_t address;
  uint32_t value;
} signal_at;

typedef struct {
  const qb_range *ranges;
  int nranges;
  qb_commands *out;
  signal_at signals[MAX_SIGNALS];
  uint32_t nsignals;
  uint32_t program_lo, program_hi;
  int program_set; /* bit 0: low half, bit 1: high half */
} walk;

static int inside(const walk *w, uint64_t at, uint64_t len, const char *name) {
  for (int i = 0; i < w->nranges; i++) {
    const qb_range *r = &w->ranges[i];
    if (at >= r->from && at < r->to && len <= r->to - at)
      return !strcmp(r->name, name);
  }
  return 0;
}

static uint64_t address(const uint32_t *lo_hi) {
  return lo_hi[0] | (uint64_t)lo_hi[1] << 32;
}

static void take_register(walk *w, uint32_t reg, uint32_t value) {
  if (reg == REG_PROGRAM_LO)
    w->program_lo = value, w->program_set |= 1;
  if (reg == REG_PROGRAM_HI)
    w->program_hi = value, w->program_set |= 2;
}

static const char *registers_from_table(walk *w, const uint32_t *b, uint32_t len) {
  if (len != 4)
    return "odd register table packet";
  uint32_t count = b[3] & 0x3fff;
  if (!inside(w, address(b), 8ull * count, "QSSR"))
    return "register table outside QSSR";
  const uint32_t *pairs = (const uint32_t *)(uintptr_t)address(b);
  for (uint32_t i = 0; i < count; i++)
    take_register(w, pairs[2 * i] & 0xffff, pairs[2 * i + 1]);
  return 0;
}

static const char *dispatch(walk *w, const uint32_t *b, uint32_t len) {
  uint64_t program = (uint64_t)w->program_lo << 8 | (uint64_t)(w->program_hi & 0xff) << 40;
  if (w->program_set != 3 || !(inside(w, program, 4, "QSSR") || inside(w, program, 4, "libSceAgc")))
    return "shader outside QSSR and libSceAgc";
  if (len != 4 || !b[0] || !b[1] || !b[2] || (uint64_t)b[0] * b[1] * b[2] > MAX_GROUPS)
    return "unlikely dispatch size";
  w->out->dispatches++;
  w->out->groups += b[0] * b[1] * b[2];
  return 0;
}

static const char *signal(walk *w, const uint32_t *b, uint32_t len) {
  if (len != 7)
    return "odd signal packet";
  if (!inside(w, address(b + 2), 8, "context"))
    return "signal outside the context block";
  if (w->nsignals == MAX_SIGNALS)
    return "too many signals";
  w->signals[w->nsignals++] = (signal_at){address(b + 2), b[4]};
  w->out->signals++;
  return 0;
}

/* A wait that nothing before it ends would hang the GPU. */
static const char *wait(walk *w, const uint32_t *b, uint32_t len) {
  if (len != 8)
    return "odd wait packet";
  for (uint32_t i = w->nsignals; i-- > 0;) {
    if (w->signals[i].address != address(b + 1))
      continue;
    if (w->signals[i].value != b[3])
      break;
    w->out->waits++;
    return 0;
  }
  return "a wait nothing earlier signals";
}

static const char *packet(walk *w, uint32_t op, const uint32_t *b, uint32_t len) {
  switch (op) {
  case OP_NOP:
  case OP_FLUSH:
    return 0;
  case OP_MARKER: /* a register only a profiler reads */
    return b[0] != 0x342 || len > 3 ? "a write other than a marker" : 0;
  case OP_WRITE_DATA: /* the driver's text label, into a register only a profiler reads */
    return len < 4 || len > 40 || b[0] != 0x06010000 || b[1] != 0xc343 || b[2]
               ? "a write other than a text label"
               : 0;
  case OP_EVENT:
    return b[0] != 0x407 ? "unexpected event" : 0;
  case OP_SET_REGISTERS:
    for (uint32_t i = 1; i < len; i++)
      take_register(w, (b[0] & 0xffff) + i - 1, b[i]);
    return 0;
  case OP_SET_REGISTERS_FROM_TABLE:
    return registers_from_table(w, b, len);
  case OP_DISPATCH:
    return dispatch(w, b, len);
  case OP_SIGNAL:
    return signal(w, b, len);
  case OP_WAIT:
    return wait(w, b, len);
  default:
    return "unknown packet";
  }
}

void qb_check_commands(const uint32_t *words, uint32_t count, const qb_range *ranges, int nranges,
                       qb_commands *result) {
  walk w; /* on the stack, 4 KB: the agent has no writable data */
  w.ranges = ranges, w.nranges = nranges, w.out = result;
  w.nsignals = 0, w.program_lo = w.program_hi = 0, w.program_set = 0;
  memset(result, 0, sizeof *result);
  for (uint32_t i = 0; i < count;) {
    uint32_t header = words[i], op = header >> 8 & 0xff, len = (header >> 16 & 0x3fff) + 1;
    result->at = i;
    if (header >> 30 != 3) {
      result->bad = "not a type 3 packet";
      return;
    }
    if (op == OP_NOP && len == 0x4000) { /* a filler of one word */
      i++;
      continue;
    }
    if (len > count - i - 1) {
      result->bad = "packet runs past the end";
      return;
    }
    if ((result->bad = packet(&w, op, words + i + 1, len)))
      return;
    i += 1 + len;
  }
}
