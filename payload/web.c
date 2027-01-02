/* A web server for one page. One listening socket and a few visitors with fixed room, none of which
 * ever blocks. The idea of serving it from the payload's own waits is FGNG's (loader/web.c).
 *
 *   GET  /        the page
 *   GET  /state   menu_json()
 *   POST /set?title=<title id>&name=<setting>&value=<number>   menu_set(), then as /state
 *
 * There is no password: whoever is on the home network may change these settings. Other web sites
 * may not, though the player's browser would carry their requests here:
 *   - "Host" must be a plain address. A site's own name that suddenly means this console is
 * refused.
 *   - A change needs the header "X-QSSR", which a browser lets no other site send without asking
 *     here first, and we never say yes.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "web.h"
#include "log.h"
#include "menu.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

enum {
  VISITORS = 4,
  REQUEST = 2048,
  ANSWER = 49152, /* simultaneous game and firmware reports, logs and settings */
  PATIENCE = 5000,       /* for a visitor who does not go on, ms */
  TRY_AGAIN = 5000,      /* to open the port */
  ADDRESS_EVERY = 30000, /* the console's address is looked up */
  LONG_GONE = 15000,     /* no call for so long: maybe rest mode, so the port is opened anew */
};

typedef struct {
  int is_here, socket, is_answered;
  uint64_t since;
  size_t got, head_len, body_len, sent; /* sent: of both together */
  const char *body;
  char request[REQUEST + 1], head[512], answer[ANSWER];
} visitor;

static visitor visitors[VISITORS];
static int is_open, listener;
static uint64_t open_next, address_next, last_call;

/* ---- the answer ---- */

static void answer(visitor *v, const char *status, const char *type, const char *body, size_t len) {
  int n = snprintf(v->head, sizeof v->head,
                   "HTTP/1.1 %s\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %zu\r\n"
                   "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
                   "X-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
                   "Content-Security-Policy: default-src 'self' 'unsafe-inline'; img-src data:; "
                   "connect-src 'self' https://*.sentry.io; form-action 'none'; "
                   "frame-ancestors 'none'\r\nConnection: close\r\n\r\n",
                   status, type, len);
  v->head_len = n > 0 && n < (int)sizeof v->head ? (size_t)n : 0;
  v->body = body;
  v->body_len = len;
  v->sent = 0;
  v->is_answered = 1;
  v->since = now_ms();
}
static void refuse(visitor *v, const char *status) {
  answer(v, status, "text/plain", status, strlen(status));
}
static void answer_state(visitor *v, const char *status) {
  size_t n = menu_json(v->answer, sizeof v->answer);
  if (n)
    answer(v, status, "application/json", v->answer, n);
  else
    refuse(v, "500 Internal Server Error");
}

/* ---- the request ---- */

/* A header's value, which must be there once and fit. 0 = it is and does */
static int header(const char *request, const char *name, char *to, size_t room) {
  size_t len = strlen(name);
  int found = 0;
  for (const char *l = strstr(request, "\r\n"); l; l = strstr(l, "\r\n")) {
    l += 2;
    if (strncasecmp(l, name, len) || l[len] != ':')
      continue;
    const char *v = l + len + 1;
    v += strspn(v, " \t");
    size_t n = strcspn(v, "\r\n");
    if (found++ || n >= room)
      return -1;
    memcpy(to, v, n);
    to[n] = 0;
  }
  return found ? 0 : -1;
}

/* four numbers with dots, and maybe a port */
static int is_address(const char *host) {
  char only[16];
  struct in_addr a;
  size_t n = strcspn(host, ":");
  const char *port = host + n;
  if (n >= sizeof only || (*port && strspn(port + 1, "0123456789") != strlen(port + 1)))
    return 0;
  memcpy(only, host, n);
  only[n] = 0;
  return inet_pton(AF_INET, only, &a) == 1;
}

/* A value of the address: letters and digits only. 0 = it is there and fits */
static int parameter(const char *query, const char *name, char *to, size_t room) {
  size_t len = strlen(name);
  for (const char *p = query; p; p = strchr(p, '&')) {
    p++; /* the ? or the & */
    if (strncmp(p, name, len) || p[len] != '=')
      continue;
    const char *v = p + len + 1;
    size_t n = strcspn(v, "&");
    if (!n || n >= room)
      return -1;
    for (size_t i = 0; i < n; i++)
      if (!((v[i] >= '0' && v[i] <= '9') || ((v[i] | 32) >= 'a' && (v[i] | 32) <= 'z')))
        return -1;
    memcpy(to, v, n);
    to[n] = 0;
    return 0;
  }
  return -1;
}

static void set(visitor *v, const char *query) {
  char title[16], name[16], number[8], yes[4], *end;
  if (header(v->request, "X-QSSR", yes, sizeof yes)) {
    refuse(v, "403 Forbidden");
    return;
  }
  if (!query || parameter(query, "title", title, sizeof title) ||
      parameter(query, "name", name, sizeof name) ||
      parameter(query, "value", number, sizeof number)) {
    refuse(v, "400 Bad Request");
    return;
  }
  long value = strtol(number, &end, 10);
  int r = *end ? MENU_WRONG : menu_set(title, name, (int)value);
  if (r == MENU_WRONG)
    refuse(v, "400 Bad Request");
  else
    answer_state(v, r == MENU_DONE ? "200 OK" : "507 Insufficient Storage");
}

/* A whole request is in v->request. */
static void handle(visitor *v) {
  char line[256], host[32];
  size_t n = strcspn(v->request, "\r\n");
  if (n >= sizeof line) {
    refuse(v, "414 URI Too Long");
    return;
  }
  memcpy(line, v->request, n);
  line[n] = 0;
  char *path = strchr(line, ' '), *version = path ? strchr(path + 1, ' ') : 0;
  if (!version || strncmp(version, " HTTP/1.", 8)) {
    refuse(v, "400 Bad Request");
    return;
  }
  *path++ = *version = 0;
  if (header(v->request, "Host", host, sizeof host) || !is_address(host)) {
    refuse(v, "403 Forbidden");
    return;
  }
  char *query = strchr(path, '?');
  int is_set = strlen(path) >= 4 && !strncmp(path, "/set", 4) && (path[4] == '?' || !path[4]);
  if (is_set && !strcmp(line, "POST"))
    set(v, query);
  else if (is_set || strcmp(line, "GET"))
    refuse(v, "405 Method Not Allowed");
  else if (!strcmp(path, "/"))
    answer(v, "200 OK", "text/html", (const char *)web_page, web_page_len);
  else if (!strcmp(path, "/state"))
    answer_state(v, "200 OK");
  else
    refuse(v, "404 Not Found");
}

/* ---- the visitors ---- */

static void leave(visitor *v) {
  close(v->socket);
  v->is_here = 0;
}

static int would_wait(void) {
  return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}

static void listen_to(visitor *v) {
  ssize_t n = recv(v->socket, v->request + v->got, REQUEST - v->got, 0);
  if (n <= 0) {
    if (!n || !would_wait())
      leave(v);
    return;
  }
  v->got += (size_t)n;
  v->request[v->got] = 0;
  if (strlen(v->request) != v->got)
    refuse(v, "400 Bad Request");
  else if (strstr(v->request, "\r\n\r\n"))
    handle(v);
  else if (v->got == REQUEST)
    refuse(v, "431 Request Header Fields Too Large");
}

static void speak_to(visitor *v) {
  int in_head = v->sent < v->head_len;
  size_t all = v->head_len + v->body_len;
  const char *from = in_head ? v->head + v->sent : v->body + (v->sent - v->head_len);
  ssize_t n = send(v->socket, from, (in_head ? v->head_len : all) - v->sent, 0);
  if (n < 0 && !would_wait())
    leave(v);
  if (n <= 0)
    return;
  v->sent += (size_t)n;
  v->since = now_ms();
  if (v->sent == all)
    leave(v);
}

/* A free place, or that of somebody who came and has said nothing yet: browsers do that. */
static visitor *place_for_one(void) {
  visitor *quiet = 0;
  for (int i = 0; i < VISITORS; i++) {
    visitor *v = &visitors[i];
    if (!v->is_here)
      return v;
    if (!v->got && (!quiet || v->since < quiet->since))
      quiet = v;
  }
  if (quiet)
    leave(quiet);
  return quiet;
}

static int never_blocks(int s) {
  int f = fcntl(s, F_GETFL, 0);
  return f >= 0 && fcntl(s, F_SETFL, f | O_NONBLOCK) >= 0;
}

static void shut(void) {
  if (is_open)
    close(listener);
  is_open = 0;
  open_next = now_ms() + TRY_AGAIN;
}

static void let_in(void) {
  int s = accept(listener, 0, 0);
  if (s < 0) {
    if (!would_wait() && errno != ECONNABORTED)
      shut();
    return;
  }
  visitor *v = place_for_one();
  if (!v || !never_blocks(s)) {
    close(s);
    return;
  }
  v->is_here = 1;
  v->socket = s;
  v->is_answered = 0;
  v->got = 0;
  v->request[0] = 0;
  v->since = now_ms();
}

/* ---- the port and the address ---- */

static void open_port(void) {
  static int told;
  int yes = 1;
  struct sockaddr_in a;
  int s = socket(AF_INET, SOCK_STREAM, 0);
  open_next = now_ms() + TRY_AGAIN;
  if (s < 0)
    return;
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET;
  a.sin_port = htons(WEB_PORT);
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
  if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 8) || !never_blocks(s)) {
    if (!told++)
      say("no settings page yet: port %d, error %d", WEB_PORT, errno);
    close(s);
    return;
  }
  listener = s;
  is_open = 1;
}

/* Which address would we send from? "Connecting" a datagram socket sends nothing. The place asked
 * for is one that is kept for examples and nobody has. */
static void tell_address(void) {
  static uint32_t told;
  struct sockaddr_in a;
  socklen_t n = sizeof a;
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  address_next = now_ms() + ADDRESS_EVERY;
  if (s < 0)
    return;
  memset(&a, 0, sizeof a);
  a.sin_family = AF_INET;
  a.sin_port = htons(9);
  a.sin_addr.s_addr = htonl(0xc0000201);
  int bad =
      connect(s, (struct sockaddr *)&a, sizeof a) || getsockname(s, (struct sockaddr *)&a, &n);
  close(s);
  uint32_t is = ntohl(a.sin_addr.s_addr);
  if (bad || !is || is >> 24 == 127 || is == told)
    return;
  told = is;
  tell("settings on your phone or computer: http://%u.%u.%u.%u:%d", is >> 24, is >> 16 & 255,
       is >> 8 & 255, is & 255, WEB_PORT);
}

/* ---- all of it ---- */

static void serve(int ms) {
  struct pollfd p[VISITORS + 1];
  visitor *who[VISITORS + 1] = {0};
  nfds_t n = 0;
  if (is_open)
    p[n++] = (struct pollfd){.fd = listener, .events = POLLIN};
  for (int i = 0; i < VISITORS; i++)
    if (visitors[i].is_here) {
      who[n] = &visitors[i];
      p[n++] = (struct pollfd){.fd = visitors[i].socket,
                               .events = visitors[i].is_answered ? POLLOUT : POLLIN};
    }
  int ready = n ? poll(p, n, ms) : -1;
  if (ready < 0)
    sleep_ms(ms);
  uint64_t now = now_ms();
  for (nfds_t i = 0; i < n; i++) {
    if (!who[i])
      continue;
    int speaks = ready > 0 && p[i].revents;
    /* who came before a game's start and spoke during it is heard */
    if (now - who[i]->since > PATIENCE && !(speaks && !who[i]->got))
      leave(who[i]);
    else if (speaks)
      who[i]->is_answered ? speak_to(who[i]) : listen_to(who[i]);
  }
  if (is_open && ready > 0 && p[0].revents) /* last: it may give a place away */
    p[0].revents &(POLLERR | POLLHUP | POLLNVAL) ? shut() : let_in();
}

void web_wait(int ms) {
  uint64_t now = now_ms(), until = now + (uint64_t)ms;
  if (last_call && now - last_call > LONG_GONE) {
    shut();
    open_next = 0;
  }
  if (!is_open && now >= open_next)
    open_port();
  if (is_open && now >= address_next)
    tell_address();
  do {
    now = now_ms();
    serve(now < until ? (int)(until - now) : 0);
    now = now_ms();
  } while (now < until);
  last_call = now;
}
