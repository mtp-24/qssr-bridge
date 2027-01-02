# How it works

**PSSR and QSSR.** Games made for the PS5 Pro call Sony's PSSR library, which exists only on a Pro. QSSR is a
related upscaler that also runs on a base PS5. It takes the same inputs: colour, depth, motion and this frame's
sub-pixel shift. So a game that already prepares those for PSSR can feed QSSR.

**Three pieces.**

```
your computer      payload/  a process on the console, outside the game: checks, gets in, watches
the console        agent/    our code inside the game: starts QSSR, records its commands, checks them
                   core/     makes the copy of your library that a game can load
                   games/    what is different for each game
```

## From sending to playing
1. The payload checks the firmware, that it is the only copy, and your library file.
2. It waits for a game it knows. It reads only.
3. Some games need one thing done while they start (`early`). GTA 6 keeps all graphics memory for itself, so its pool is
   made 80 MB smaller; QSSR has no room otherwise. Pragmata's is made 64 MB smaller in the same way.
4. Ten seconds after the game's libraries are in, everything is checked: version, imports, every place that will be
   changed, a few unused bytes for a starter. What can be read from the running game is not written down per game: its SDK
   words, where its graphics library keeps its state, and whether a backport changed an import. So a backport and the
   original can share one description.
5. It makes a copy of your library for this game. Two things change, three on an older firmware: our agent goes into unused space at the ends of its
   code and constants, and the "made with SDK" mark becomes the game's own, since a game refuses a newer library.
   Where the console lacks one of three small system functions, the library's jump to it leads to ours (`agent/stand_ins.c`).
6. The controller import points at our starter for one call. That starts a thread, and the import is put back. **The
   payload never attaches to the game**: attaching broke file streaming in FF7 Rebirth.
7. On that thread the game loads the copy. QSSR gets its memory and context.
8. A few pointers in the game now lead to the agent, the controller read last. FF7 Rebirth, Silent Hill 2,
   Stellar Blade and Pragmata do 7 and 8 in another order: the pointers first, then memory on the game's own thread. From here on the payload watches,
   tells you what happens, and repairs a pointer the system resets. When the game ends, the payload forgets
   it and goes back to step 2. After a crash, or if anything may be left in the game, it ends instead.

## A frame
The game's code calls the agent where it would call its upscaler. The agent fills in one description (`qb_frame`),
and `qb_record` has QSSR write its GPU commands. Before anything is sent, every command is read back and checked: only
known commands, only memory that belongs to QSSR, and exactly the number of dispatches measured for this size. If anything
is off, the frame is refused. Three refusals close together switch QSSR off.

QSSR takes the place of the game's own upscaler. The two never both run for one picture.

## The player's settings
The buttons work inside the game (`agent/button.c`); the payload notices and saves them (`payload/settings.c`). The settings
page goes the other way. `payload/web.c` is a server without threads that answers only in the payload's quiet waits,
never while something is half done in a game. `payload/menu.c` knows what may be shown and changed. A change for the game
that runs is saved, then written as one 8-byte word into the agent's state, with its own inverse in the upper half. The
agent does it once, at the next controller read, and says so in `served`.

## Rules that must hold
- Check everything first, then change. Nothing is written into a game that is not exactly as expected.
- The controller read goes in last. If one change fails, those before it are taken back.
- A read or write that quietly does nothing counts as failed.
- Nothing of one game may reach the next: every value kept outside a function is set anew for each game.
- If nothing got into the game, or all is put back, the payload leaves that game alone and waits for the next. Anything else
  is a bad end.
- The settings page is never needed: whatever goes wrong with it, QSSR goes on. A crash there would end the payload, so
  it stays small, takes no memory, and every length is checked.
- After a bad end the run marker stays, and the next run asks for a restart of the console. After the restart it goes on; on
  a firmware that is new, QSSR stays off until the player wants another try.
- Sizes in `core/qssr_sizes.h` are measured, never guessed.

## A firmware nobody has tried
A game's version that nobody has added is left alone. If the game brings marks, `payload/new_version.c`
looks for its known places in the running program, by reading only, for the report: see "A further version" in ADD-A-GAME.md.
The marks are made by `tools/marks.py` from the game's build header and a readable copy of the program. The report names the
game (its title id and version), and for a controller import that never links it carries the actual slot value, the expected
function and where the NID actually is, so "another mod" and "a moved import" can be told apart.

Marks from several versions of one game can be combined (`tools/marks.py --combine`): each version's code is a different view,
so their union covers more addresses (one that no code in version A references may be referenced statically in version B), and
agreement between marks from *different* versions is stronger than between marks from one.

A setting whose object is made when the program runs is not reached by code at all in the still file: its registration stores
the object a little after loading the setting's name. For those, `tools/marks.py` anchors the mark on the name text itself
(`qb_string_mark`): `search_strings` finds `lea rsi,[rip+name]`, then the `mov [rip+addr],rax` right after it, and reports
`addr`. The name tells the settings apart where their code is identical; its bytes are not game code, so carrying them in a
mark leaks nothing.

For a new version, the report includes import slots and up to 32 bytes at each confidently matched
address. An unopposed but uncertain validation site may include an eight-byte sample marked `candidate`.
These samples help compare builds. Missing sites, changes to object layouts and startup behavior
can still require a matching program or console test.

Two games on one engine share the engine's code byte for byte (only the linking-dependent bytes differ). `tools/fingerprint.py`
turns a run of that code into a fingerprint that can be looked for in another game's program: where it fits is the engine's
plug-in there, and the game's own calls to it can be followed from that point. This was tried once, and it held: a fingerprint
of Pragmata's plug-in start-up is found, byte for byte, in Resident Evil Requiem's program, so the plug-in's place in a
same-engine game can be found without the game's own build header.

`payload/firmware.c` decides whether QSSR may run: on the firmwares in its list `known`, always. On any other one,
`payload/firmware_check.c` looks at the first PS5 game that opens, by reading only:
- the kernel's list of the game's libraries, in the form the SDK knows (`payload/module.h`);
- whether they have every function that QSSR's library imports (`payload/library_needs.h`, made by `tools/library_needs.py`)
  and that this payload calls itself (`payload/needs.h`);
- whether the start-up code of `libSceAgc` is one that `payload/agc.c` knows.

That game is left alone, since some games have to be changed before all this could be read. The answer is kept in
`/data/qssr-bridge/firmware.txt`, and so is that the player was asked how QSSR runs (`asked` instead of `passed`), so the question
comes once. The report on the settings page holds what a developer needs: which functions are missing, a
number for each library's build (the same number on two firmwares: the same build), and where the start-up code keeps its
places if it is another one. It holds no code.

A build number does not by itself name a firmware: a backport's `fakelib` can ship a `libSceAgc` built with an older SDK, and
the same build can appear on several consoles. The library's own SDK words (in its program headers) say what SDK it was built
with; read those rather than guessing from the build number. Each Sentry issue is one console and one session — its firmware,
game and library build belong together, not to a global map.

A graphics library that is too old is not the end: a backport may bring a newer one. So on every
firmware each of our games is looked at again before QSSR goes in (`firmware_suits_game`), which also says which stand-ins its copy needs. Games with an `early` step are
prepared before that can be read; if one of them turns out not to suit, its next start is left as it is.

**The library file.** `core/library_build.c` knows the builds in `QSSR_BUILD_TABLE`. It opens a signed copy, ignores the SDK mark, and
takes out functions that others have put in for older firmwares. A hash of all that gets loaded then tells whether it is a library we know
(that of 12.00 was made from four prepared copies, which all led to the same one); only then is it used, and our own stand-ins go in where needed.
**To add a build**, compare it with a known one first: the parts, the functions' places, the data and the free room must be the
same. Then add a line to the table, and run `make test-real` with it in the `qssr` folder.

**To add a firmware** after somebody has seen QSSR work there: add it to `known`, and to the README. If the payload needs more
from the system than before, raise `NEEDS_VERSION`, so that all is looked at again.

## A game whose title is not in the list

A backport can re-label a game, so its title id is not one of the known ones even though the program is the same. `choose_game`
(`payload/session.c`) then matches it by program signature, by reading only: the import count, the controller import slot, and
the game's `checks[]` code fingerprints. If exactly one game matches, that one is adopted under the *running* title (for settings
and the copy's folder); the normal `check_all()` still runs afterwards as the safety net, so a wrong match is refused before
anything is written. Games with an `early` step are not matched this way: they change memory before their
imports can be read, so they stay title-matched.

The signature is exact: it recognises *one specific version* under a different title id, not a newer version. A different
version has different code, so its import count or `checks[]` bytes differ and it is refused as "another version"; adding it is
a code change (see ADD-A-GAME.md), the same as before.

## The graphics library's idle state

QSSR touches `libSceAgc` only when it is in the one idle state where QSSR's own start finds nothing left to do; otherwise that
start would change the game's graphics. `agent/qssr.c` checks `version` (13), `fresh` (0), `ready` (1) and `list` (0). It does
**not** require `second` to be 0: `second` is a second AGC version a game may have registered (an older SDK's own), not work left
to do, and the library never writes it. This is what lets a backport whose `libSceAgc` was made with an older SDK run QSSR.
