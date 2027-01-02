# Adding a game

A game qualifies if its program already has PSSR code, version 1 or 2. This is reverse-engineering work, and most of the
time goes into reading the game. The steps are in this order so that you have something useful early: steps 1 to 5 need no
console, and a pull request that stops there is welcome too.

## Is it worth it?
QSSR gives time back when the graphics chip is the limit and the game draws well above 1080p, and a better picture when the
game has no modern upscaler. If the game already holds its frame limit, the time stays hidden. Look for that limit early.

## The rule: copy what the game does with PSSR
Read how the game works with PSSR on a PS5 Pro before you write anything, and do the same with QSSR: what it calls and
what it leaves out, the drawing sizes, the texture bias, the passes around it. Leave the game's way only where it needs a
Pro's hardware, and say why. **Never run two upscalers for one picture**: QSSR takes the place of the game's own.

## What you write
```
games/<name>/build_<version>.h   every address of that version, each with a note where it comes from
games/<name>/agent.c, agent.h    inside the game: its data into a qb_frame, and what to do around it
games/<name>/game.c              outside: where to connect, and the optional steps
docs/<NAME>.md                   one page: what the game does with PSSR, what you copied, what not and why
```
The build and the list of games pick the folder up by themselves. Start from the nearest one:
- **The game calls PSSR 1** (imports from `libScePsml`): `games/ff7_rebirth` or `games/silent_hill_2`, or
  `games/stellar_blade` if it also has another upscaler such as FSR 2 to take turns with, or
  `games/pragmata` if its engine changes upscalers by itself, or leaves no memory free. `agent/pssr1.c` and
  `payload/pssr1.h` do most of the work, for the "900" and the "1100" entry points. You write how the game's own upscaler setting
  is read and set, and how its PSSR start-up is run. `pssr1_game_prepare` (limits the drawing size just before QSSR goes on; 0 if
  the game never draws too large), `pssr1_game_went_off` (puts the game's own settings back) and
  `pssr1_game_hold` (do yours still hold?) may stay empty.
- **Anything else**, such as an engine of its own or PSSR 2: `games/gta6`, and the section on it below.

**A further version of the same game** needs another `build_<version>.h` and a five-line `game_<version>.c`; the shared part goes
into `game.h`, as in `games/silent_hill_2`. The payload picks the version by its number of imports. If the code itself has
to differ, let a define in the build header say so.

**Help with a new version of a game**: `tools/marks.py` makes "marks" from the version you have, so that a player can
report a new version without sharing a copy of the program. There are two kinds:
- **Code marks**: short stretches of code around each use of an address, kept as hashes (nothing of the game's code can be read
  back from them). The payload looks for them (`payload/search.c`), only by reading, and puts the addresses in its report.
- **String marks** (`qb_string_mark`): for a setting whose object is made only when the program runs, so no code reaches it in
  the still file. Its registration stores the object a little after loading the setting's name (Unreal's `r.*`). The mark carries
  the name text, not code, and `search_strings` follows `lea rsi,[rip+name]` to the `mov [rip+addr],rax` right after it. A name
  tells settings apart where their code is identical, and its bytes are not game code, so carrying them leaks nothing.
```
python3 tools/marks.py eboot.bin games/<name>/build_<version>.h <PREFIX> games/<name>/marks_<version>.h
```
Set `.marks` in `game.c`, and make them again whenever the build header changes.

Compare the reported import slots, addresses and validation samples with the existing build header.
In `EXECUTE 62eae60 2`, two marks agree. A score of `2:1` indicates a conflicting match, `~2` indicates
indirect evidence and `-` indicates a missing match. Treat any line marked `candidate` as unverified.
A report can support a draft profile when the layout is unchanged. It cannot prove object layouts,
starter space or startup timing. Verify those separately before enabling a build.

**Another region** has another title id, and the payload knows a game only by that. Never just change the id: first run step
1 on that region's program. If the number of imports, the slots and the code at your addresses are the same, add
the id to the game's `other_titles`. The ids there now came without a look at those programs; the payload's own checks refuse one that differs. If not, treat it as another version, with a build header of its
own (`build_01.007_eu.h`, say).

## 1. Find the numbers (no console)
You need your own decrypted copy of the program (`eboot.elf`).
```
python3 tools/imports.py eboot.elf
```
It prints the number of imports, and for each import its slot (the address your hook names), its function id and its
library. It names the few functions that matter here, and says where the starter fits: 0x200 unused, zero, writable bytes in
one 16 KB page, normally behind the last used byte of the writable part. For any other function, look for its id: Sony makes
it from the function's name, and public lists of these ids ("NIDs") exist. Imports from `libScePsml...` are the PSSR calls.

You do not need the game's SDK words, the addresses of its graphics library, or a second description for a backport of the
same version: the payload finds those out itself. An import may be linked, not linked yet, or, with `may_answer_0`,
answered by a backport's own function instead.

## 2. Read the game (no console)
- Where it calls PSSR, and its own upscaler, with colour, depth, motion, output and this frame's shift. Its Pro path shows the
  signs and scales. Do not guess them.
- What it does before and after PSSR, and what its own upscaler leaves behind for the next frame.
- What picks the upscaler, and what else changes with that choice.
- When its upscalers put settings back. Often only when a scene is next drawn, so wait for a sign of that, not for a time: see
  "When nothing is drawn" in `docs/STELLAR-BLADE.md`.
- Which thread makes the picture.
- How much direct memory it leaves. QSSR needs 45 to 84 MB, see `core/qssr_sizes.h`. If it takes all, see `early` below.

Write this down in the game's page under `docs/`: it is worth a pull request by itself.

If the game draws at a pair of sizes that is not in `core/qssr_sizes.h`, measure it with the real library, as
`tests/real/frames.c` calls it.

## 3. The agent (no console)
It has no imports, no writable data and no tables of pointers. All it keeps is in one state block that starts with
`qb_state`. The build stops with a message if it breaks one of these rules, or if it is larger than 11 KB of code.
- `qb_setup(ready, keep_free)`: call it until it no longer says `QB_AGAIN`.
- `qb_record(&frame, at)`: 0 means the commands at `at` are good. Otherwise send nothing, call `qb_refuse(why)`, and let the
  game's own upscaler make that same picture.
- `pre_exposure` in `qb_frame` is what the game multiplied its colours by, or 1. A wrong value darkens fine detail in dark
  scenes. For PSSR 1 games `agent/pssr1.c` works it out from the game's own frame data.
- `qb_switch_pressed(...)` and `qb_flip()`: in your controller read. Please keep the button the same for all games.
  What the settings page asks for comes in here too, so there is nothing to do for it.

### A game with an engine of its own
`agent/pssr1.c` does all of this for PSSR 1 games. Without it, your `agent.c` must:
- **Say when it is ready.** `qb_setup` stops at `QB_QSSR_READY`. When the game's side is ready too, and `qb.last_step` is at least
  `QB_READY`, set `qb.want = qb.start_on`, then `qb.step = QB_READY`. Before that neither the button nor QSSR does anything.
- **Keep the counters** the payload watches: `qb.pad_reads` at each controller read, `qb.pictures` for each picture whoever
  makes it, `qb.frames` for each by QSSR, `qb.drawing` (1 while QSSR makes them), `qb.other_size` (pictures in a row of a size that
  does not fit, 0 when it fits). `qb_record` and `qb_refuse` keep the rest.
- **Start afresh** when frames were missed: set `qb.reset`, and give it to the next `qb_frame`.
- **Mind the stack.** QSSR needs 96 KB on the thread that makes the picture. That can't be told from inside every game. In
  `games/gta6` each such thread adds itself to a list in the state, the payload's `tick` looks its stack up with `stack_left` and
  sets `ok`, and until then the game's own upscaler makes the picture.

## 4. The payload side (no console)
Fill in every field of `qb_game` (`payload/game.h` explains each). A hook names its place, what must be there now, and your
function. The controller read must be the last hook.
- **A hook on an import** has a function id and a library. **A hook in a table** of the program, such as an object's
  functions, has neither: `stock_off` says which function of the program must be there now.
- **`setup_off`**: your agent's set-up function, which the payload calls on a thread of its own before any hook goes in. 0 if
  the agent sets itself up at the controller reads, as with `agent/pssr1.c`.
- **`sharpness`**: QSSR's own sharpening at the start, in tenths. 0, none, unless a player found a better value.
- **`sizes`**: the drawing sizes the player may choose from, in lines, the usual one first. The button, the message and
  the saving are shared. The agent finds the wanted one's number in `qb.size` and brings it about: see `follow_size` in
  `games/gta6/agent.c` and `quality_wanted` in `games/pragmata/agent.c`. Leave it out if there is no choice.
  `stock_size` is the one of them, if any, that means the game as it is, without QSSR.
  `most_size_changes`: how often it may change before the game has to be opened again; count in `qb.size_changes`.
- **`counts_pictures`**: 1 if `qb.pictures` is a true count. The settings page then shows the frame rate without QSSR too.
- **`starts_off`**: 1 if QSSR was found to be no gain in this game. It then waits for the button.
- **`fill_state`**: puts the hooked functions' real addresses into the state, so that your code can call them.
- **`checks`**: code that your agent calls or answers to and that no hook proves. Its bytes are compared before anything is written.
- **`early`**: only for what must be done while the game starts and QSSR can't run without, such as leaving memory free. The
  game must then be opened after the payload. It can't be used if a game has several versions.
- **`undo`**: if `early` changed something that must not stay when QSSR stays off, puts it back.

`make test` finds badly written title ids, two descriptions that would hide each other, a wrong last hook, too many hooks and badly
placed spare bytes.

## 5. Test on a computer
1. `make test`
2. `make test-real LIBS=<folder>` (see [tests/README.md](../tests/README.md)): add your game's scenes to `tests/real/frames.c`
   and a pretend game to `tests/real/session.c`. Then make a mistake on purpose, such as a wrong sign, and see that a test
   catches it.

No console, or not the game? Open a pull request now, and say so. Somebody else can do step 6.

## 6. On a console
Offline, with saves backed up. `make STAGE=1` (`STAGE=0` first if the game has an `early` step), then 2, 3, 4 and the release.
Load a save, open the menu and change area each time. Stop at the first crash and read the log.

## What is accepted
Only QSSR. No frame rate options, fixes, tweaks or support for other mods. A change to a game is fine only if QSSR can't
run without it. No Sony or game files, code or listings. How to send it in: [CONTRIBUTING.md](../CONTRIBUTING.md).
