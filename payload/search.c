/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "search.h"
#include <string.h>

enum { PAGE = 0x1000, PIECE = 16 * PAGE, BUCKETS = 1024, NONE = 0xffff };

static uint8_t piece[QB_MARK_LEN + PIECE];
static uint8_t can_start[0x10000 / 8]; /* does any key start with these two bytes? */
static uint16_t first[BUCKETS], next[QB_MAX_MARKS];
static struct {
  uint32_t fits, says; /* how often the mark fits; what it says */
} seen[QB_MAX_MARKS];

static uint32_t bucket(uint32_t key) {
  return key * 2654435761u >> 22;
}

static int fits(const qb_mark *m, const uint8_t *b) {
  uint64_t h = 0xcbf29ce484222325;
  for (int i = 0; i < m->len; i++)
    if (m->mask >> i & 1)
      h = (h ^ b[i]) * 0x100000001b3;
  return h == m->hash;
}

/* `from`: where the piece starts in the program */
static void look(const qb_marks *m, uint32_t from, uint32_t len, uint32_t old) {
  for (uint32_t i = 0; i + 4 <= len; i++) {
    uint32_t key;
    memcpy(&key, piece + i, 4);
    if (!(can_start[(key & 0xffff) / 8] >> (key & 7) & 1))
      continue;
    for (uint32_t k = first[bucket(key)]; k != NONE; k = next[k]) {
      const qb_mark *q = &m->marks[k];
      if (q->key != key || i < q->key_at || i - q->key_at + q->len > len)
        continue;
      uint32_t start = i - q->key_at;
      if (start + q->len <= old || !fits(q, piece + start)) /* seen with the piece before */
        continue;
      uint32_t at = from + start + (uint32_t)q->at;
      if (q->after >= 0) {
        int32_t number;
        memcpy(&number, piece + start + (uint32_t)q->at, 4);
        at += 4 + (uint32_t)q->after + (uint32_t)number;
      }
      seen[k].fits++;
      seen[k].says = at;
    }
  }
}

static int is_direct(const qb_mark *q) {
  return q->after >= 0 || (q->at >= 0 && q->at < q->len);
}

/* A mark that fits in several places says nothing. */
static void count(const qb_marks *m, qb_found *found) {
  memset(found, 0, sizeof *found * (size_t)m->nplaces);
  for (int k = 0; k < m->nmarks; k++) {
    int votes = 0, all = 0, direct = 0;
    qb_found *f = &found[m->marks[k].of];
    if (seen[k].fits != 1)
      continue;
    for (int j = 0; j < m->nmarks; j++) {
      if (m->marks[j].of != m->marks[k].of || seen[j].fits != 1)
        continue;
      int same = seen[j].says == seen[k].says;
      all++, votes += same, direct += same && is_direct(&m->marks[j]);
    }
    if (votes > f->votes)
      *f = (qb_found){seen[k].says, (uint8_t)votes, (uint8_t)(all - votes), (uint8_t)direct};
  }
}

long search_code(const qb_marks *m, const search_reader *r, uint64_t base, uint32_t len,
                 qb_found *found) {
  uint32_t unread = 0, old = 0;
  memset(can_start, 0, sizeof can_start);
  memset(first, 0xff, sizeof first);
  memset(seen, 0, sizeof seen);
  for (int k = 0; k < m->nmarks; k++) {
    uint32_t key = m->marks[k].key, b = bucket(key);
    can_start[(key & 0xffff) / 8] |= (uint8_t)(1u << (key & 7));
    next[k] = first[b];
    first[b] = (uint16_t)k;
  }
  /* The end of each piece stays in front of the next: a mark may lie across. */
  for (uint32_t at = 0; at < len; at += PIECE) {
    uint32_t n = len - at < PIECE ? len - at : PIECE;
    if (!r->go_on())
      return -1;
    for (uint32_t i = 0; i < n; i += PAGE) {
      uint32_t part = n - i < PAGE ? n - i : PAGE;
      if (r->read(base + at + i, piece + old + i, part)) {
        memset(piece + old + i, 0, part);
        unread += PAGE / 1024;
      }
    }
    look(m, at - old, old + n, old);
    if (n == PIECE) {
      memmove(piece, piece + old + n - QB_MARK_LEN, QB_MARK_LEN);
      old = QB_MARK_LEN;
    }
  }
  count(m, found);
  return unread;
}
