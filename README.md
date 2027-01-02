# QSSR Bridge

One payload that gives PS5 games Sony's QSSR upscaler on a base PS5. Send it once after the console starts, then open
and close your games as you like. It enables QSSR, with a page for its settings, and does nothing else.

**Prerelease status.** Short gameplay checks covered the five previously supported games on firmware 14.42
and the Pragmata backport on 4.03. Resident Evil Requiem is experimental and still needs console testing.
GTA 6 sometimes reported that its startup space was occupied. Closing and reopening the game worked in our tests.
Long sessions, FF7 Rebirth fights and cutscenes, and rest mode remain unverified.

**What to expect.** The picture is about as good as the game's own, or better where the game has no modern upscaler. The
gain is time: with the frame limit opened by a separate payload, FF7 Rebirth ran at 57 to 61 pictures a second instead of 50
to 53, and Stellar Blade mostly at 63 to 80 instead of 54 to 65 (the second figure from 23 seconds only). At a limit of 60 most of that stays hidden.

| Game | Version | Picture | On a console |
|---|---|---|---|
| [FF7 Rebirth](docs/FF7-REBIRTH.md) | 01.080 (PPSA08668) | **Performance mode only**: up to 1080p, made into 4K | runs, December 2026 |
| [GTA 6](docs/GTA-6.md) | 01.002.001 (PPSA38500) | 1080p made into 4K | runs, December 2026 |
| [Pragmata](docs/PRAGMATA.md) | 01.200.000 (PPSA02530) | 1536x864 made into 4K | runs, December 2026 |
| [Resident Evil Requiem](docs/RESIDENT-EVIL-REQUIEM.md) | 01.200.000 (PPSA31246), 780-import backport | 1080p to 4K, from the game's FSR 1 path | experimental, starts off, console test pending |
| [Silent Hill 2](docs/SILENT-HILL-2.md) | 01.006 (PPSA08709), backport | up to 1080p, made into 4K | runs, December 2026 |
| | 01.006, original | the same | untested |
| | 01.007 (PPSA08709) | up to 1080p, made into 4K | runs at about 60 pictures a second, December 2026 |
| [Stellar Blade](docs/STELLAR-BLADE.md) | 01.014.001 (PPSA13195) | **Balanced mode only**: up to 1080p, made into 4K | runs, December 2026 |

The same version from another region is accepted too, if it turns out to be the same program. Nobody has tried one yet: FF7 Rebirth PPSA08664, 08666 and 08670,
GTA 6 PPSA01547, Silent Hill 2 PPSA08710, Stellar Blade PPSA13196, 13197 and 13198. The version must be the one in the table. On another version
of a listed game QSSR stays off, but QSSR Bridge looks at it: please send the report from the settings page, it helps to add that version.

Seen to work on firmware 14.42, and on 4.03 in a backport that brings its own `libSceAgc` (Pragmata 1.200.00). It is made to run
on others too: on any other firmware the payload first looks whether all is there, see below.

## Use
1. Get `libScePsmlMfsr2b.prx` from a game **you own** that comes with it. It is not in this repository, and please do
   not ask for it or share it. The payload checks it and says if yours does not fit. The files
   of SDK 12.00 and 13.00 are accepted: as they are, signed for homebrew, or prepared for an older firmware. Only the one of 13.00
   has run on a console so far. The name may also end in `.sprx`.
2. Put it on the console at `/data/qssr-bridge/libScePsmlMfsr2b.prx`. You do this once.
3. Send `qssr-bridge.elf`. It says "ready: open your game now", or that your firmware is new to it: see below.
4. Open the game. QSSR defaults to on except in Resident Evil Requiem. Saved settings take priority. In FF7 Rebirth, QSSR starts about half a minute after the game starts
   reading the controller, often still at the title. In GTA 6 it is once the game draws its world.

**GTA 6 and Pragmata must be opened after the payload is sent.** FF7 Rebirth may be open already.

The payload stays loaded. When a game closes, it waits for the next one. Send it again only after a restart of the
console. After a crash it stops and says so: then restart the console and send it again. To have it at every start, add it to the
autoload list of your payload manager.

**L3 + D-pad Left** (hold the left stick in, press left) switches QSSR off and on in every game.
**L3 + D-pad Up and Down** make QSSR's picture sharper and softer, in steps of 10 %. It starts without sharpening.
**L3 + D-pad Right** takes the next drawing size: 1080p, 900p, 720p or stock 1440p without QSSR in GTA 6, 864p, 1080p or 720p in Pragmata. The other
games have no choice yet. The games do not see the D-pad while L3 is held. In GTA 6 the size can change 12 times before the game has to be opened again. All choices are kept for each game, also after a restart, in
`/data/qssr-bridge/settings.txt`. Delete the file to go back to the usual settings.

### Other firmwares
On a firmware nobody has reported yet, the first PS5 game you open is **only looked at**: the payload reads whether the
system has all the functions QSSR needs, and changes nothing. It takes about 15 seconds, at most a minute and a half. Best
use one of the games above, a backport too.
- All is there: close the game. From the next start on QSSR runs in the games above. That it *may* work is all we know then.
- Something is missing: QSSR stays off.

Either way, **please report it** with the buttons on the settings page. The PS5 asks for it only once, the first time QSSR runs.
If the console stops, a game ends badly or the console
is switched off with a game open on such a firmware, QSSR stays off there until you choose *Try again* on that page, or delete
`/data/qssr-bridge/firmware.txt`. Reading a system this deep can always stop the
console, so save first.

Older firmwares lack a few functions:
- Three small ones of the system: QSSR Bridge brings its own.
- Newer ones of the graphics library. A backport often brings a newer copy of that library, and then QSSR may run in that game.
  So each game is looked at again when it opens, and QSSR stays off in the ones that lack something. A game that needs no
  backport uses the firmware's own library, which may be too old.

No message at all after sending the payload means that the payload SDK does not know the firmware.

### Tell us how it went
At the end of the settings page, tap *It works* or *Something is wrong*. That sends us the firmware, the game, its frame rate
and the last messages, with a note if you like. You need no account, and the PS5 needs no internet: your phone or computer
sends it. *See the report* shows the text first, and nothing is sent until you tap.

Reports go to a private inbox at [Sentry](https://sentry.io), a service for problem reports, and only the makers of QSSR
Bridge read them. The page says what else Sentry sees. If a report can't be sent, for example because an ad blocker stops
it, you can report on GitHub from the same place. If the report is too long to fill in automatically,
use **See the report → Copy** and paste the full text into the issue. Remove private details before posting.

### The settings page
The same settings, for every game, on a phone or computer in **the same home network**: when the payload starts it shows an
address such as `http://<the console's address>:8716`. The game that runs is on top, with its frame rate (in most games
only while QSSR is on) and what QSSR is doing. What you change there works at once; for the other games, the next time you
open them. It can also switch the buttons off for a game that needs L3 + D-pad itself; the page then is the only way to
change something, short of deleting the settings file. The page does not answer while a game starts: for ten seconds or more, in GTA 6 maybe for
minutes.

It needs no internet. It has no password: anybody in your home network can change these settings and press *Try again*, and nothing else. Never
make the port reachable from outside. If the port is taken there is no page, and everything else works.

FF7 Rebirth: choose Performance mode. In Graphics mode QSSR waits.

Stellar Blade: choose Balanced. In the other graphics modes and in photo mode QSSR waits.

There is nothing to set up. If something is not as expected, the payload changes nothing and says why. The full story is in
`/data/qssr-bridge/log.txt`. After a bad end it asks you to restart the console first; that is on
purpose. If it still asks after a restart, delete `/data/qssr-bridge/running`.

GTA 6 itself hangs when you close it on a console like this, with or without this payload, so save first. On a firmware that is
new to QSSR Bridge that counts as a bad end: QSSR stays off until you choose *Try again* on the settings page. That needs a
separate fix, which is not part of this project. Without one, the payload reports a crash.

Back up your saves, and stay off the internet while you use it. The settings page needs only your home network.

## Other mods
QSSR Bridge touches only the few places it needs. If another mod already holds one of them, QSSR stays off. It ran together
with two payloads that only raise the frame limit, of FF7 Rebirth and of Stellar Blade. Others were not tried.

## Build
You need LLVM with its linker (on a Mac: `brew install llvm lld`), Python 3 and
[ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk).
```
make test                            # needs no SDK, no console and no Sony file; on a Mac
make PS5_PAYLOAD_SDK=/path/to/sdk    # gives build/qssr-bridge.elf
```
The SDK must know the kernel of the console's firmware. For 14.42, its main branch does since 23 December 2026; the release v0.50 does not.
In an older one, add 14.42 in `crt/kernel.c`, which has the same addresses as 14.22, and build the SDK again:
```
   case 0x14220000:
+  case 0x14420000:
```
The builds that ran on a console were made that way. A build with the SDK's main branch has not been tried.

## Add a game
See [docs/ADD-A-GAME.md](docs/ADD-A-GAME.md) and [CONTRIBUTING.md](CONTRIBUTING.md). How it all works: [docs/HOW-IT-WORKS.md](docs/HOW-IT-WORKS.md).

## Thanks
To [JohninNL1](https://github.com/JohninNL1) and aucontrairemoncapitane for their help, and to everybody who sends a report.

## Licence
GPL-3.0-or-later. Whose work this builds on: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Not connected with Sony
or any game's makers.
