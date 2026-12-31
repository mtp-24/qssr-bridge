# Silent Hill 2 01.006 and 01.007 (PPSA08709)
Addresses: `games/silent_hill_2/build_01.006.h` and `build_01.007.h`. The payload tells the versions apart by their number of
imports, 1771 and 1882.

## What the game does with PSSR
- Its Unreal Engine has a PSSR 1 plug-in: nine calls. 01.006 uses the "900" entry points, 01.007 (a much newer engine) the
  "1100" ones, whose frame data has eight more bytes behind the drawn size.
- The plug-in starts once with the engine, hears "not a Pro" and stays off. `r.PSSR.Enabled` switches it, in place of the
  engine's own upscaler.
- When it goes on it also changes the drawing size (50 %, 1920x1080, at quality 2) and two texture settings, and 01.006 stops the
  game from varying its size. It does not put these back.

## What we copy
- The plug-in's start-up runs once more on the main thread and hears "yes, a Pro" only there. `agent/pssr1.c` answers.
- Quality 2, the game's default. Quality 5 (2557x1439) worked in an earlier build, but cost too
  much time; now QSSR takes 1920x1080 at most here.
- The plug-in stops the game if it can't reserve the memory PSSR asks for, and 0 can't be reserved. So we ask for 64 KB.

## What we do not copy, and why
- **Varying size**: 01.006 holds the size fixed. The game may vary it in both versions, up to 1920x1080: QSSR can take that,
  and it is faster.
- **Texture sharpness**: the plug-in makes textures about 0.7 of a level sharper than the game's own. QSSR shimmered in leaves,
  and this is the first suspect, so the game's values stay.
- **The settings** the plug-in changes are kept and put back when QSSR goes off. If the player picks another graphics mode
  meanwhile, that choice is what comes back.
- **The material value "PSSR"**, 1 on a Pro: the game writes it only at certain moments, so our button would leave a wrong one.
- The graphics library's Pro flags and the shaders' scratch size: they belong to the Pro's chip.

## Backport or original
| | Original | The backport we studied |
|---|---|---|
| "Is this a Pro?" | the system's function | a "return 0" inside the program |
| `libSceAgc` | the console's | its own build: other addresses, same logic |

The payload sees this by itself. The addresses of 01.006 were read from the backport.

## Seen on a console (December 2026)
Measured with earlier builds, where QSSR worked at 2720x1536 and took about twice as long. Not measured since.

| | QSSR on | QSSR off |
|---|---|---|
| 01.006, Performance mode | 44 to 50 pictures a second | 49 to 53 |
| 01.007 | 57 to 60 | the same: the game's limit |

01.006 reads the controller four times for a picture, 01.007 once.

## Open
- Shimmering leaves: not judged since the textures keep the game's own sharpness.
- Changing the graphics mode while QSSR is on was only tested on a computer.
- The original 01.006 has not been tried.
