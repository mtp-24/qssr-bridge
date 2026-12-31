# FF7 Rebirth 01.080 (PPSA08668)
Addresses: `games/ff7_rebirth/build_01.080.h`.

## What the game does with PSSR
- Its Unreal Engine calls Sony's PSSR 1, the "900" entry points: thirteen imports in a row. On a base PS5 that library does not
  exist, and the upscaler's start-up stops at "is this a Pro?".
- One setting picks the upscaler: 0 its own, 2 PSSR. Only one of them runs.
- With PSSR the game draws down to 33.33 % of the output's sides, and `r.DeviceCorrector.Resolution.Segment` is 0. In
  Performance mode it is 1: then the last step gives each 2x2 block of pixels one colour.

## What we copy
- The start-up runs once more on the main thread and hears "yes, a Pro" only there. `agent/pssr1.c` answers the calls.
- The game's own setting switches between its upscaler and QSSR.
- The 2x2 blocks are off while QSSR is on, and the game's own value comes back after it.
- The exposure is worked out from the frame's data the way Sony's library does it.

## What we do not copy, and why
- The smallest drawing size is 40 % (1536x864), not 33.33 %.
- The graphics library's Pro flags: they belong to the Pro's chip.
- The largest is 50 % (1920x1080), not 70.83 %, because QSSR works at 1920x1080 here: about 1.4 ms a picture instead of
  2.7 ms at 2720x1536 (an idle speed test). The limit is set, and kept, a moment before QSSR goes on, so that no picture
  begun earlier is too large. Both sizes are put back when QSSR goes off. On a console,
  with a separate payload that opens 120 Hz: 57 to 61 pictures a second with QSSR and 50 to 53 without (31 December 2026).
- Graphics mode draws more than that, so QSSR waits there.

## Seen on a console (December 2026)
QSSR on and off both hold the game's limit of 60. With QSSR, then still working at 2720x1536,
the game drew at 1536x864 to 1870x1052, and no frame was refused. Most likely
a shader mod was loaded in these runs; the game without mods is still to be measured.

## Open
Long sessions, fights, cutscenes and rest mode.
