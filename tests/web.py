#!/usr/bin/env python3
"""Asks the settings page's server everything a good, a bad and a broken visitor would.
usage: web.py <server> <port> <its settings file>
SPDX-License-Identifier: GPL-3.0-or-later"""
import json, os, random, socket, subprocess, sys, time

server, port, settings = sys.argv[1], int(sys.argv[2]), sys.argv[3]
bad = 0


def check(good, what):
    global bad
    bad += not good
    print("ok  " if good else "FAIL", "page:", what)


def raw(data, wait=3.0, pieces=1):
    s = socket.create_connection(("127.0.0.1", port), wait)
    s.settimeout(wait)
    out = b""
    try:
        for i in range(pieces):
            s.sendall(data[i * len(data) // pieces:(i + 1) * len(data) // pieces])
            if pieces > 1:
                time.sleep(.02)
        while True:
            got = s.recv(65536)
            if not got:
                break
            out += got
    except OSError:
        pass
    s.close()
    return out


def ask(line, host=f"127.0.0.1:{port}", more="", **how):
    out = raw(f"{line} HTTP/1.1\r\nHost: {host}\r\n{more}\r\n".encode(), **how)
    head, _, body = out.partition(b"\r\n\r\n")
    return (int(head.split()[1]) if head else 0), head.decode(), body


def put(title, name, value, more="X-QSSR: 1\r\n", **how):
    return ask(f"POST /set?title={title}&name={name}&value={value}", more=more, **how)


def game(state, title):
    return next(g for g in state["games"] if g["title"] == title)


def start(*arg):
    p = subprocess.Popen([server, *arg], stdin=subprocess.PIPE)
    for _ in range(100):
        try:
            socket.create_connection(("127.0.0.1", port), 1).close()
            return p
        except OSError:
            time.sleep(.05)
    sys.exit("FAIL page: the server did not start")


def end(p):
    p.stdin.close()
    return p.wait(10)


GTA, PRAGMATA, SH2, REQUIEM = "PPSA38500", "PPSA02530", "PPSA08709", "PPSA31246"
if os.path.exists(settings):
    os.remove(settings)
p = start(GTA)

code, head, body = ask("GET /")
check(code == 200 and body.strip().endswith(b"</html>") and f"Content-Length: {len(body)}" in head, "it is there, all of it")
check("frame-ancestors 'none'" in head and "Access-Control" not in head, "and no other site may show or use it")
check(ask("GET /", pieces=9)[0] == 200, "a request in pieces")
code, _, body = ask("GET /state")
state = json.loads(body)
titles = sorted(set(subprocess.check_output([server, "--titles"], text=True).splitlines()))
check(code == 200 and sorted(g["title"] for g in state["games"]) == titles, "every game once")
check(state["live"]["title"] == GTA and state["live"]["rate"] == 41, "the one that runs")
check(state["live"]["runs"] == "PPSA00001", "and its own title id, for the report")
check(game(state, PRAGMATA)["usual"] == 1 and game(state, GTA)["usual"] == 1, "what is suggested")
check(game(state, PRAGMATA)["on"] == 1 and game(state, GTA)["sizes"][0] == 1080, "the usual settings")
check(game(state, REQUIEM)["usual"] == 0 and game(state, REQUIEM)["on"] == 0, "Requiem is opt-in")
check('a "message" with <b>marks</b> and a \\' in state["messages"], "messages come through whole")

for name, value, key, then in (("on", 0, "on", 0), ("sharpness", 70, "sharpness", 70), ("size", 900, "size", 900),
                               ("buttons", 0, "buttons", 0)):
    code, _, body = put(GTA, name, value)
    check(code == 200 and game(json.loads(body), GTA)[key] == then, f"{name} of the game that runs")
code, _, body = put(PRAGMATA, "size", 720)
check(code == 200 and game(json.loads(body), PRAGMATA)["size"] == 720, "a setting of another game")
put(PRAGMATA, "on", 1)
text = open(settings).read()
check(f"{GTA} qssr=off sharpness=70 size=900 buttons=off GTA 6\n" in text and f"{PRAGMATA} qssr=on size=720 Pragmata\n" in text,
      "all of it is kept in the file")

before = text
wrong = [("PPSA99999", "on", 1), (GTA, "buttons", 2), (GTA, "on", 2), (GTA, "sharpness", 45), (GTA, "sharpness", 110), (GTA, "size", 1081),
         (GTA, "size", 99999999), (GTA, "size", "9e2"), (GTA, "size", ""), (GTA, "size", "-1"), (GTA, "name", 1),
         (SH2, "size", 1080), ("%50", "on", 1), ("A" * 40, "on", 1)]
check(all(put(*w)[0] == 400 for w in wrong), "values that are not allowed")
check(ask("POST /set")[0] == 403 and ask("POST /set", more="X-QSSR: 1\r\n")[0] == 400, "a change of nothing")
check(put(GTA, "on", 1, more="")[0] == 403, "another site's request: no change without our header")
check(put(GTA, "on", 1, more="X-QSSR: 1\r\n", host=None or "evil.example")[0] == 403, "nor under another name")
check(all(ask("GET /state", host=h)[0] == 403 for h in ("evil.example", "localhost", "1.2.3.4.evil.example", "1.2.3",
      "127.0.0.1:80a", "1.2.3.4:8716:1", "", "[::1]")), "only a plain address is a good Host")
check(raw(b"GET /state HTTP/1.1\r\n\r\n").startswith(b"HTTP/1.1 403"), "no Host")
check(ask("GET /state", more="Host: evil.example\r\n")[0] == 403, "two Hosts")
check(ask("OPTIONS /set", more="Origin: http://evil.example\r\n")[0] == 405, "another site asks first: no")
check(ask(f"GET /set?title={GTA}&name=on&value=1", more="X-QSSR: 1\r\n")[0] == 405, "a link changes nothing")
check(ask("GET /../settings.txt")[0] == ask("GET /log.txt")[0] == 404, "no files")
check(raw(b"\r\n\r\n").startswith(b"HTTP/1.1 400") and raw(b"GET\r\n\r\n").startswith(b"HTTP/1.1 400"), "no request")
check(raw(b"GET /\0 HTTP/1.1\r\n\r\n").startswith(b"HTTP/1.1 400"), "a zero in it")
check(raw(b"A" * 2048).startswith(b"HTTP/1.1 431"), "too long")
check(ask("GET /" + "a" * 600)[0] == 414, "too long an address")
check(open(settings).read() == before, "after all that the file is as before")

quiet = [socket.create_connection(("127.0.0.1", port)) for _ in range(12)]
check(ask("GET /state")[0] == 200, "visitors who say nothing keep nobody out")
half = []
for _ in range(4):
    half.append(socket.create_connection(("127.0.0.1", port)))
    half[-1].sendall(b"GET /")
time.sleep(5.6)
check(ask("GET /state")[0] == 200, "nor do those who stop half way, for long")
for s in quiet + half:
    s.close()

os.chmod(settings, 0)
check(put(PRAGMATA, "on", 0)[0] == 507, "what can't be saved is said")
os.chmod(settings, 0o600)

seed = int(os.environ.get("SEED", time.time()))
rnd = random.Random(seed)
good = [f"GET / HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n", f"GET /state HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\n\r\n",
        f"POST /set?title={GTA}&name=size&value=900 HTTP/1.1\r\nHost: 127.0.0.1\r\nX-QSSR: 1\r\n\r\n"]
parts = [b"\r\n", b" ", b"?", b"&", b"=", b":", b"\0", b"\xff", b"%", b"HTTP/1.", b"Host", b"title=", b"9" * 30, b"A" * 300]
until, n = time.time() + 12, 0
while time.time() < until and n < 4000 and p.poll() is None:  # more would use up this computer's ports
    b = bytearray(rnd.choice(good).encode())
    for _ in range(rnd.randint(1, 6)):
        at = rnd.randrange(len(b) + 1)
        how = rnd.randrange(4)
        if how == 0:
            b[at:at] = rnd.choice(parts) * rnd.choice((1, 1, 1, 9))
        elif how == 1:
            del b[at:at + rnd.randint(1, 20)]
        elif how == 2 and at < len(b):
            b[at] = rnd.randrange(256)
        else:
            b = b[:at]
    try:
        s = socket.create_connection(("127.0.0.1", port), 3)
    except ConnectionResetError:  # the visitor before was thrown out just now
        continue
    try:
        s.sendall(b)
        if rnd.random() < .7:
            s.shutdown(socket.SHUT_WR)
            s.settimeout(3)
            while s.recv(65536):
                pass
    except OSError:
        pass
    s.close()
    n += 1
check(p.poll() is None and ask("GET /state")[0] == 200, f"{n} broken requests (SEED={seed})")
check(end(p) == 0, "and no mistake in memory")

p = start()
state = json.loads(ask("GET /state")[2])
check("live" not in state and sorted(g["title"] for g in state["games"]) == titles, "no game runs")
check(put(SH2, "sharpness", 100)[0] == 200 and f"{SH2} sharpness=100 " in open(settings).read(), "settings for later")
check(end(p) == 0, "a clean end")

p = start(GTA, "failed")
early = socket.create_connection(("127.0.0.1", port), 10)
time.sleep(.3)
p.stdin.write(b"x")
p.stdin.flush()
time.sleep(.3)
early.sendall(f"POST /set?title={SH2}&name=on&value=0 HTTP/1.1\r\nHost: 127.0.0.1\r\nX-QSSR: 1\r\n\r\n".encode())
try:
    heard = early.recv(99).startswith(b"HTTP/1.1 200")
except OSError:
    heard = False
check(heard, "what is asked while a game starts is done after it")
live = json.loads(ask("GET /state")[2])["live"]
check("could not be set up" in live["what"] and not live["waits"], "a failure is not hidden by a change that waits")
end(p)

p = start(GTA, "full")
state = json.loads(ask("GET /state")[2])
check(state["look"] == ["a" * 7999] and state["firmware"]["report"] == ["b" * 4999] and
      len(state["notes"]) == 16, "full game and firmware reports fit together without losing text")
end(p)

p = start(GTA, "newer")
state = json.loads(ask("GET /state")[2])
check(len(state["look"]) == 3 and state["look"][0].startswith("GTA 6 PPSA01547, version 01.003.001,") and
      "live" not in state, "the look at a new version of a game")
end(p)

p = start(GTA, "lacks")
head = ask("GET /")[1]
check("connect-src 'self' https://*.sentry.io;" in head and "form-action 'none'" in head,
      "the page may only talk to the console and to where reports go")
f = json.loads(ask("GET /state")[2])["firmware"]
check(f == {"version": "4.03", "state": "failed", "result": "something is missing",
            "report": ['line "one"', "missing: +R3\\/<b>", "last"]}, "what a new firmware lacks")
check(put("firmware", "again", 0)[0] == 400 and put("firmware", "on", 1)[0] == 400, "a firmware has one button")
check(put("firmware", "again", 1, more="")[0] == 403, "another site can't press it")
check(json.loads(put("firmware", "again", 1)[2])["firmware"]["state"] == "new", "another look")
end(p)
os.remove(settings)
sys.exit(bad != 0)
