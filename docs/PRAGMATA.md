# Pragmata 01.200.000 (PPSA02530)
Addresses: `games/pragmata/build_01.200.000.h`. It runs on a console, see the end; what
is said about the game's inside was read from the program. **Open the game after the payload is sent.** "Suspected" marks what the program does not prove.

## What the game does with PSSR
- Capcom's RE Engine calls PSSR 1 itself, with nine calls to `libScePsml`: the "1100" entry points.
- PSSR and FSR 1 are two of the engine's upscalers. It keeps one object for the upscaler in use, and changes it before a
  picture when another is asked for. So there are never two.
- **A change makes the quality 0** (0x1e78710), and the new upscaler takes that over in the same step (PSSR at 0x8bde690, FSR 1 at
  0x8bc7720). At 0 it draws all of 3840x2160, until the game's own code sets the quality a picture or more later.
- PSSR starts once with the graphics (0x8b779d0) and does not ask "is this a Pro?". On a base PS5 it ends when the library
  does not load, and the engine notes that this upscaler may not be used.
- "Is this a Pro?" is asked elsewhere, at 0xe5772f and 0x1523ca6, and decides far more than the upscaler: ray tracing
  programs for the Pro's chip, graphics modes, 120 Hz. We answer nothing there.

| Mode | On a base PS5 (0xeea540) | On a Pro (0xeea520) |
|---|---|---|
| Resolution | FSR 1, ray tracing | PSSR, ray tracing |
| Frame rate | FSR 1, no ray tracing | has other modes |

- PSSR's qualities 1 to 6 draw at .8333, .6667, .6, .5, .4 and .3333 of the picture a side (0xa156a48). For 4K, 4 is
  1920x1080, 5 is 1536x864 and 6 is 1280x720. The Pro uses 4, or 5 in its high frame rate mode.
- FSR 1 at its quality 4 draws 1920x1080 (0xa156974). That this is the base PS5's choice is press reports, not proven here.
- The inputs: colour, depth (reversed: the engine sets that flag for PSSR, 0x8b7b350), motion turned into PSSR's form by a program of the
  engine, with scale 1 and 1, no exposure (1), the jitter as it is, and a reset when the view or the quality changes.
- PSSR runs before the effects after it, which then run in 4K. FSR 1 runs near the end, after them. So the Pro's way costs
  more than PSSR alone.

## What we copy
- The start-up runs once more, and then we note what its caller would: PSSR is there and may be used.
- The engine is asked for PSSR as the game's own code does it (0x70a7390), at quality 5. That code rests meanwhile. No option of
  the game changes, so none is saved.
- To go back, that code is told to ask again: it brings FSR 1 and its quality back by itself.
- We set the quality right where the new upscaler takes it over: 5 for PSSR, and 4 (1920x1080) for FSR 1 when it comes back, until
  the game's code sets its own. So no picture is drawn at a size that QSSR refuses, and none in full 4K.

## What we do not copy, and why
- **1920x1080**: the base PS5 draws that already, and FSR 1 costs almost nothing. With QSSR at the same size the game could
  only get slower.
- **The Pro's ray tracing and modes**, for a graphics chip that the base PS5 does not have.

The player can choose 1920x1080 and 1280x720 too (`PG_SIZES`).

## Memory
The game asks how much memory is free and takes all of it for its graphics (0xe57200), so QSSR would find less than 4 MB. While
the game starts, the payload changes eighteen bytes (0xe57749) so that it takes 64 MB less: 45 for QSSR, and the rest stays
free. The game's own bytes go back right after. That is why the payload must be there before the game.

## Is it worth it?
Only if the graphics chip is the limit, and only a console can tell. **A guess, nothing measured**: it assumes a picture of 18 ms in
Resolution mode, 70 % of it following the drawing size, as the number of rays does.

| Drawn at | The game | QSSR and 4K effects | Together |
|---|---|---|---|
| 1920x1080, FSR 1 | 18 ms | - | 18 ms |
| 1536x864, QSSR | about 13.5 ms | about 3.2 to 4.7 ms | about 17 to 18 ms |
| 1280x720, QSSR | about 11 ms | about 3.2 to 4.7 ms | about 14 to 16 ms |

So at 1536x864 expect about the same speed and a steadier, more detailed picture than FSR 1's. 1280x720 may come
nearer to 60, with a softer picture.

## The frame limit
30, 60 or none, from the game's option (0x6b92068). The high frame rate mode for 120 Hz needs a Pro and a fitting screen
(0x6b92cd5). Not part of this payload.

## When nothing is drawn
If no picture comes through PSSR after QSSR was switched on, for about three seconds, or one second as long as none ever
came, FSR 1 comes back. The picture may stand still until then. QSSR tries again after ten seconds, then after twenty, and
so on up to a minute. After twenty tries in a row, about a quarter of an hour, it goes off and says so; L3 + D-pad Left
tries again. This also covers the case that the engine's programs for PSSR are missing on a base PS5; the same file holds
them, so this is unlikely. Once QSSR has drawn, a film or a loading screen changes nothing.

## Open
- Everything a console shows: the direction of motion, HDR on and off, the picture, the time.
- Which thread reads the controller, and how often. The start-up runs there. At 60 pictures it is 180 reads a second; the waits assume that. Whether it follows the picture rate is not known.
- Whether the game misses the 64 MB: long play, and several areas.
- The studied copy brings its own `libScePsml`. The calls go to us before they reach it, so a copy without it should work the
  same.
- Another version of the game, such as 1.21, has other addresses and is refused.

## Seen on a console (31 December 2026)
QSSR went on at the first try and drew over 33,000 pictures from 1536x864, none refused, in one session of about a quarter
of an hour. It was switched off and on many times, and the game closed cleanly. The picture looks good to the tester. It holds about 60 pictures a second,
the game's limit, so the gain in time is not known. The base PS5's menu has no choice of frame rate. The controller is read
180 times a second; that build's log took each read for a picture, and its waits were three times too short. Both are corrected since.

### Above 60 (the same day, with a separate 120 Hz payload)

One spot, standing still, the PS5's own picture count, on, off and on again:

| | Pictures a second | A picture takes |
|---|---|---|
| QSSR, 1536x864 to 4K | 88, then 90 | about 11.2 ms |
| The game's own FSR 1 | 99 | about 10.1 ms |

So here QSSR costs about 1 ms more than it saves. The likely reason: the effects after it run in 4K,
as on the Pro. The display mode in use was not noted, and no heavy scene was measured.

The two pictures were judged about the same, and hair better without QSSR. QSSR **starts on** in
this game now, and the button switches it off; an earlier build had it start off for this reason.

**In the Resolution mode** it is another matter: 64 pictures a second with QSSR and 66 without (15.6 and
15.1 ms), one spot, one stretch of each. Judged with QSSR: no jagged edges and steadier wires. So there
it is worth switching on.

**Drawn at 1920x1080** (the size button): about 73 a second with QSSR and 87 without, in one
spot, from the two stretches around a switch (13.7 and 11.5 ms). With QSSR's own sharpening (option
flag 8) at full it was judged sharper than the stock picture. From 1536x864 the same sharpening made no
visible difference, and the picture stayed softer than stock.

On a console, 31 December 2026, standing still in one place, the frame limit opened by a separate payload: 57 pictures a second
from 1080p, 66 from 864p and 72 from 720p; 71 to 72 with QSSR off, by the game's own upscaler. No frame refused. The player found
the picture right at all three sizes.

### The 1.200.00 backport on firmware 4.03 (2 January 2027)

The same version as a backport for firmware 4.03 runs QSSR. Its `fakelib` brings `libSceAgc` build `82a0a6fcd0701581`
(SDK 9.04, the same SDK words `09040001 04000031` as the eboot) and its own `sceKernelIsTrinityMode`. QSSR went on at the first
try and drew at 864p, none refused, sharpness up to 100 % by the button. Two things were needed in the payload for this:
a backport's own function in place of `sceKernelIsTrinityMode` is accepted (`payload/program.c`), and `libSceAgc`'s `second`
field is not required to be 0 (`agent/qssr.c`, see HOW-IT-WORKS.md).

A follow-up test with the v0.4.0 candidate loaded an existing save and confirmed camera controls.
The bridge reported 88–89 fps at 864p with zero frames refused in that scene. L3 + D-pad Left
switched QSSR off and back on. An earlier saved choice of off still took precedence over the new default.
