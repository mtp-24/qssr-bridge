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
A game's version that nobody has added is left alone. If the game brings marks (`games/gta6`), `payload/new_version.c` first
looks for its known places in there, by reading only, for the report: see "A further version" in ADD-A-GAME.md.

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

A graphics library that is too old is not the end: a backport may bring a newer one. So on every
firmware each of our games is looked at again before QSSR goes in (`firmware_suits_game`), which also says which stand-ins its copy needs. GTA 6 and Pragmata are
prepared before that can be read; if one of them turns out not to suit, its next start is left as it is.

**The library file.** `core/library_build.c` knows the builds in `QSSR_BUILD_TABLE`. It opens a signed copy, ignores the SDK mark, and
takes out functions that others have put in for older firmwares. A hash of all that gets loaded then tells whether it is a library we know
(that of 12.00 was made from four prepared copies, which all led to the same one); only then is it used, and our own stand-ins go in where needed.
**To add a build**, compare it with a known one first: the parts, the functions' places, the data and the free room must be the
same. Then add a line to the table, and run `make test-real` with it in the `qssr` folder.

**To add a firmware** after somebody has seen QSSR work there: add it to `known`, and to the README. If the payload needs more
from the system than before, raise `NEEDS_VERSION`, so that all is looked at again.
