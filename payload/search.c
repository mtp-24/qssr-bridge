/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "search.h"
#include <string.h>

enum { PAGE = 0x1000, PIECE = 16 * PAGE, BUCKETS = 1024, NONE = 0xffff };

static uint8_t piece[QB_MARK_LEN + PIECE];
static uint8_t can_start[0x10000 / 8]; /* does any key start with these two bytes? */
static uint16_t first[BUCKETS], next[QB_MAX_MARKS];
static struct {
  uint32_t fits, says, start; /* how often the mark fits; its answer and matched code */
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
      at += (uint32_t)q->extra;
      seen[k].fits++;
      seen[k].says = at;
      seen[k].start = from + start;
    }
  }
}

static int is_direct(const qb_mark *q) {
  return q->after >= 0 || (q->at >= 0 && q->at < q->len);
}

/* A mark that fits in several places says nothing. */
static void count(const qb_marks *m, qb_found *found) {
  uint8_t independent[QB_MAX_MARKS] = {0};
  for (int k = 0; k < m->nmarks; k++) {
    if (seen[k].fits != 1)
      continue;
    independent[k] = 1;
    for (int j = 0; j < k; j++)
      if (independent[j] && m->marks[j].of == m->marks[k].of && seen[j].says == seen[k].says &&
          seen[j].start < seen[k].start + m->marks[k].len &&
          seen[k].start < seen[j].start + m->marks[j].len) {
        independent[k] = 0;
        break;
      }
  }
  memset(found, 0, sizeof *found * (size_t)m->nplaces);
  for (int k = 0; k < m->nmarks; k++) {
    int votes = 0, all = 0, direct = 0;
    qb_found *f = &found[m->marks[k].of];
    if (!independent[k])
      continue;
    for (int j = 0; j < m->nmarks; j++) {
      if (m->marks[j].of != m->marks[k].of || !independent[j])
        continue;
      int same = seen[j].says == seen[k].says;
      all++, votes += same, direct += same && is_direct(&m->marks[j]);
    }
    if (votes > f->votes)
      *f = (qb_found){seen[k].says, votes, all - votes, direct};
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
        unread += part;
      }
    }
    look(m, at - old, old + n, old);
    if (n == PIECE) {
      memmove(piece, piece + old + n - QB_MARK_LEN, QB_MARK_LEN);
      old = QB_MARK_LEN;
    }
  }
  count(m, found);
  return unread / 1024 + (unread % 1024 != 0);
}

/* Where a setting's registration stores the object it just made, after loading the name. The mov
 * is read on its own (it may cross the piece in hand). */
static void find_strings(const qb_marks *m, const search_reader *r, const qb_memory *data,
                         uint64_t base, uint32_t from, uint32_t len, uint32_t old,
                         uint32_t code_len, qb_found *anchors) {
  for (uint32_t i = 0; i + 7 <= len; i++) {
    int32_t disp;
    uint64_t target;
    if (i + 7 <= old) /* the lea was seen whole with the piece before */
      continue;
    if (piece[i] != 0x48 || piece[i + 1] != 0x8d || piece[i + 2] != 0x35)
      continue; /* lea rsi, [rip+disp] */
    memcpy(&disp, piece + i + 3, 4);
    target = base + from + i + 7 + (int64_t)disp;
    for (int s = 0; s < m->nstrings; s++) {
      const qb_string_mark *q = &m->strings[s];
      uint8_t text[128], tail[0x47];
      if (q->len > sizeof text || data->read(target, text, q->len) ||
          memcmp(text, q->text, q->len))
        continue;
      /* the name is here: the store of the object it made is a little on */
      uint32_t start = from + i + 7, room = code_len - start;
      if (room > sizeof tail)
        room = sizeof tail;
      if (room < 7 || r->read(base + start, tail, room))
        continue;
      for (uint32_t j = 0; j + 7 <= room; j++) /* mov [rip+disp], rax */
        if (tail[j] == 0x48 && tail[j + 1] == 0x89 && tail[j + 2] == 0x05) {
          int32_t d2;
          qb_found *f = &anchors[q->of];
          memcpy(&d2, tail + j + 3, 4);
          uint32_t at = start + j + 7 + (uint32_t)d2;
          if (!f->votes)
            *f = (qb_found){at, 2, 0, 1};
          else if (f->at != at)
            f->other = 1;
          break;
        }
    }
  }
}

long search_strings(const qb_marks *m, const search_reader *r, const qb_memory *data, uint64_t base,
                    uint32_t len, qb_found *found) {
  uint32_t unread = 0, old = 0;
  if (!m->strings || !m->nstrings || !data)
    return 0;
  qb_found anchors[QB_MAX_PLACES] = {0};
  for (uint32_t at = 0; at < len; at += PIECE) {
    uint32_t n = len - at < PIECE ? len - at : PIECE;
    if (!r->go_on())
      return -1;
    for (uint32_t i = 0; i < n; i += PAGE) {
      uint32_t part = n - i < PAGE ? n - i : PAGE;
      if (r->read(base + at + i, piece + old + i, part)) {
        memset(piece + old + i, 0, part);
        unread += part;
      }
    }
    find_strings(m, r, data, base, at - old, old + n, old, len, anchors);
    if (n == PIECE) {
      memmove(piece, piece + old + n - QB_MARK_LEN, QB_MARK_LEN);
      old = QB_MARK_LEN;
    }
  }
  for (int i = 0; i < m->nplaces; i++) {
    qb_found *f = &found[i], *a = &anchors[i];
    if (!a->votes)
      continue;
    if (!f->votes) {
      *f = *a;
    } else if (a->other) {
      f->other++;
    } else if (f->at == a->at) {
      f->votes += a->votes;
      f->direct++;
    } else if (f->votes >= a->votes) {
      f->other += a->votes;
    } else {
      a->other = f->votes + f->other;
      *f = *a;
    }
  }
  return unread / 1024 + (unread % 1024 != 0);
}
