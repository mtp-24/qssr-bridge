/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "thread.h"
#include "log.h"
#include <string.h>

typedef struct {
  uint32_t claimed, started, failed, quit; /* 0x00 */
  uint64_t thread, create, detach, original;
  volatile uint32_t asked, done; /* 0x30 */
  uint64_t fn, args[6], answer, usleep, stack;
  uint32_t ended, zero;
} mailbox;

enum { SPARE_ATTR = 0x1e0 /* the system's pthread_attr_t is one pointer; a thread id follows */ };

#define AT(field) offsetof(mailbox, field)
_Static_assert(AT(asked) == 0x30 && AT(fn) == 0x38 && AT(args) == 0x40 && AT(answer) == 0x70 &&
                   AT(usleep) == 0x78 && AT(stack) == 0x80 && AT(ended) == 0x88,
               "the code below uses these");
/* The game may still be on the starter's last instructions when the first thread has ended: they
 * use `claimed` and `original`, so the path must not lie over those. */
_Static_assert(SPARE_DATA >= SPARE_FIRST + AT(args) &&
                   SPARE_DATA + SPARE_PATH_LEN + 4 <= SPARE_FIRST + AT(ended) &&
                   SPARE_FIRST + sizeof(mailbox) <= SPARE_SECOND &&
                   SPARE_SECOND + sizeof(mailbox) <= SPARE_ATTR && SPARE_ATTR + 16 <= QB_SPARE_LEN,
               "must fit");

#ifdef __APPLE__
#define SYM(x)        "_" #x
#define SECTION_START ".text\n"
#define SECTION_END
#else
#define SYM(x)        #x
#define SECTION_START ".pushsection .text\n"
#define SECTION_END   ".popsection\n"
#endif
/* The bytes that go into the game: 0x00 stands in for the controller read, 0x60 is the thread. */
/* clang-format off */
#define START SYM(starter_code)
__asm__(SECTION_START ".p2align 4\n" START ":\n"
        /* once: start the thread. Always: go on to the real function. */
        "push %rdi\n push %rsi\n push %rdx\n push %rcx\n"
        "push %r8\n push %r9\n push %rbx\n push %rbp\n"
        "mov %rsp, %rbp\n and $-16, %rsp\n"
        "lea " START "+0xc0(%rip), %rbx\n" /* the first mailbox */
        "xor %eax, %eax\n mov $1, %ecx\n lock cmpxchg %ecx, (%rbx)\n jne 2f\n"
        "lea 0x10(%rbx), %rdi\n xor %esi, %esi\n"
        "lea " START "+0x60(%rip), %rdx\n mov %rbx, %rcx\n"
        "call *0x18(%rbx)\n mov %eax, 8(%rbx)\n test %eax, %eax\n jnz 1f\n"
        "mov 0x10(%rbx), %rdi\n call *0x20(%rbx)\n"
        "1: movl $1, 4(%rbx)\n"
        "2: mov %rbp, %rsp\n pop %rbp\n pop %rbx\n pop %r9\n pop %r8\n"
        "pop %rcx\n pop %rdx\n pop %rsi\n pop %rdi\n"
        "jmp *" START "+0xe8(%rip)\n"
        ".org " START "+0x60, 0xcc\n"
        /* the thread: rbx = its mailbox */
        "push %rbp\n push %rbx\n push %r12\n mov %rdi, %rbx\n mov %rsp, 0x80(%rbx)\n"
        "3: cmpl $0, 0xc(%rbx)\n jne 5f\n"
        "mov 0x30(%rbx), %r12d\n cmp 0x34(%rbx), %r12d\n je 4f\n"
        "mov 0x40(%rbx), %rdi\n mov 0x48(%rbx), %rsi\n mov 0x50(%rbx), %rdx\n"
        "mov 0x58(%rbx), %rcx\n mov 0x60(%rbx), %r8\n mov 0x68(%rbx), %r9\n"
        "xor %eax, %eax\n call *0x38(%rbx)\n"
        "mov %rax, 0x70(%rbx)\n mov %r12d, 0x34(%rbx)\n jmp 3b\n"
        "4: mov $2000, %edi\n call *0x78(%rbx)\n jmp 3b\n"
        "5: movl $1, 0x88(%rbx)\n xor %eax, %eax\n pop %r12\n pop %rbx\n pop %rbp\n ret\n"
        ".org " START "+0xc0, 0xcc\n" SECTION_END);
/* clang-format on */
extern const uint8_t starter_code[];
enum { THREAD_CODE = 0x60 };

static int read_box(const qb_memory *m, uint64_t box, mailbox *b) {
  memset(b, 0, sizeof *b);
  if (!m->read(box, b, sizeof *b))
    return 0;
  memset(b, 0, sizeof *b);
  return -1;
}

int spare_is_free(const qb_memory *m, uint64_t spare) {
  uint8_t b[QB_SPARE_LEN];
  if (read_surely(m, spare, b, sizeof b))
    return 0;
  for (unsigned i = 0; i < sizeof b; i++)
    if (b[i]) {
      say("spare byte 0x%x is 0x%x", i, b[i]);
      return 0;
    }
  return 1;
}

/* Only over our own starter: another mod may have taken the slot meanwhile. */
static int put_slot_back(const qb_memory *m, wait_fn wait, uint64_t slot, uint64_t spare,
                         uint64_t original) {
  for (int i = 0; i < 10; i++) {
    uint64_t now = 0;
    if (!read_surely(m, slot, &now, 8)) {
      if (now != spare)
        return 0;
      if (!write_surely(m, slot, &original, 8))
        return 0;
    }
    wait(20);
  }
  return -1;
}

thread_result thread_first(const qb_memory *m, wait_fn wait, uint64_t spare, uint64_t slot,
                           uint64_t original, const thread_functions *f, int seconds,
                           const char **why) {
  const uint64_t box = spare + SPARE_FIRST;
  uint8_t bytes[SPARE_SECOND] = {0};
  mailbox b = {.create = f->create, .detach = f->detach, .original = original, .usleep = f->usleep};
  memcpy(bytes, starter_code, SPARE_FIRST);
  memcpy(bytes + SPARE_FIRST, &b, sizeof b);
  *why = "the starter can't be written";
  if (write_surely(m, spare, bytes, sizeof bytes))
    return THREAD_NOT_STARTED;

  *why = "the controller import can't be changed";
  int changed = !write_surely(m, slot, &spare, 8);
  for (int i = 0; changed && i < seconds * 50; i++) {
    wait(20);
    if (!read_box(m, box, &b) && b.started)
      break;
  }
  int entered = 0;  /* or it can't be told */
  if (!b.started) { /* taken back; the game may be in it this very moment */
    uint32_t one = 1;
    entered = read_box(m, box, &b) || b.claimed;
    entered |= m->write(box + AT(claimed), &one, 4) != 0;
  }
  if (put_slot_back(m, wait, slot, spare, original)) {
    *why = "the controller import could not be put back";
    return THREAD_NOT_BACK;
  }
  if (!b.started) {
    wait(200);
    entered |= read_box(m, box, &b);
  }
  if (!b.started) {
    if (changed)
      *why = entered ? "the game did not finish starting our thread"
                     : "the game did not read the controller";
    return entered ? THREAD_FAILED : THREAD_NOT_STARTED;
  }
  if (b.failed) {
    say("starting a thread gave %u", b.failed);
    *why = "the game could not start our thread";
    return THREAD_NOT_STARTED;
  }
  for (int i = 0; i < 250; i++) {
    if (!read_box(m, box, &b) && b.stack)
      return THREAD_OK;
    wait(20);
  }
  *why = "our thread did not run";
  return THREAD_FAILED;
}

thread_result thread_call(const qb_memory *m, wait_fn wait, uint64_t box, uint64_t fn,
                          const uint64_t args[6], int ms, uint64_t *answer) {
  mailbox b;
  if (read_box(m, box, &b) || b.asked != b.done || !b.stack || b.ended)
    return THREAD_FAILED;
  uint32_t id = b.asked + 1;
  if (write_surely(m, box + AT(fn), &fn, 8) || write_surely(m, box + AT(args), args, 48) ||
      m->write(box + AT(asked), &id, 4))
    return THREAD_FAILED;
  for (int t = 0; t < ms; t += 5) {
    wait(5);
    if (read_box(m, box, &b) || b.done != id)
      continue;
    *answer = b.answer;
    return THREAD_OK;
  }
  return THREAD_STUCK;
}

/* The code stays where it is: the game may still be on its last instructions. */
int thread_end(const qb_memory *m, wait_fn wait, uint64_t box) {
  uint32_t one = 1;
  mailbox b;
  if (m->write(box + AT(quit), &one, 4))
    return -1;
  for (int i = 0; i < 100; i++) {
    wait(20);
    if (!read_box(m, box, &b) && b.ended == 1)
      return 0;
  }
  return -1;
}

uint64_t thread_stack(const qb_memory *m, uint64_t box) {
  mailbox b;
  return read_box(m, box, &b) ? 0 : b.stack;
}

thread_result thread_second(const qb_memory *m, wait_fn wait, uint64_t spare,
                            const thread_functions *f, uint64_t stack, const char **why) {
  const uint64_t first = spare + SPARE_FIRST, box = spare + SPARE_SECOND, attr = spare + SPARE_ATTR;
  mailbox b = {.usleep = f->usleep};
  uint64_t answer = 0, id = 0;
  *why = "the second thread's place can't be written";
  if (write_surely(m, box, &b, sizeof b))
    return THREAD_FAILED;
  const struct {
    uint64_t fn, args[6];
    const char *failed;
  } steps[] = {
      {f->attr_init, {attr}, "the thread's settings could not be made"},
      {f->attr_stack, {attr, stack}, "the thread's stack could not be set"},
      {f->create, {attr + 8, attr, spare + THREAD_CODE, box}, "the second thread could not start"},
  };
  const char *failed = 0;
  int made = 0;
  for (unsigned i = 0; i < 3 && !failed; i++) {
    thread_result r = thread_call(m, wait, first, steps[i].fn, steps[i].args, 5000, &answer);
    *why = steps[i].failed;
    if (r == THREAD_STUCK)
      return r;
    if (r || (int)answer)
      failed = steps[i].failed;
    else
      made = i + 1;
  }
  if (made) {
    if (thread_call(m, wait, first, f->attr_end, (uint64_t[6]){attr}, 5000, &answer) ==
        THREAD_STUCK)
      return THREAD_STUCK;
  }
  if (failed) {
    *why = failed;
    return THREAD_FAILED;
  }
  *why = "the second thread did not run";
  if (!read_surely(m, attr + 8, &id, 8) && id &&
      thread_call(m, wait, first, f->detach, (uint64_t[6]){id}, 5000, &answer) == THREAD_STUCK)
    return THREAD_STUCK;
  for (int i = 0; i < 250; i++) {
    if (!read_box(m, box, &b) && b.stack)
      return THREAD_OK;
    wait(20);
  }
  return THREAD_FAILED;
}
