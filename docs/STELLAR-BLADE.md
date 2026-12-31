# Stellar Blade 01.014.001 (PPSA13195)
Addresses: `games/stellar_blade/build_01.014.001.h`. It runs on a PS5, see below. Choose the graphics mode **Balanced**: QSSR works
there and waits in the others.

## What the game does with PSSR
- Its Unreal Engine 4.26 has a PSSR 1 plug-in, linked to `libScePsml` with thirteen calls: the "900" entry points, as in FF7
  Rebirth.
- The plug-in starts once with the engine. It looks at the game's own note of "is this a Pro?", hears no and stays off.
- `r.SIE.PSSR.Enable` switches it. When it goes on it also sets six numbers once: temporal upsampling, 32 samples, no scaling of
  the samples, the direction of the jitter, and textures one level sharper. Nothing puts these back.
- The game applies a graphics mode in one function. It switches both upscalers off, chooses a device profile, waits five
  pictures and then switches on the one that this mode wants.

| Mode | On a base PS5 | On a Pro |
|---|---|---|
| Graphic | 4K, no upscaler; FSR 2 in some cutscenes | the same |
| Balanced | FSR 2 | FSR 2 when chosen in the menu; the same function can also give it PSSR |
| Performance | neither | neither |
| Pro | becomes Graphic | PSSR |
| Pro Max | becomes Graphic | neither: 4K |

The drawing sizes are in the game's data files, which were not read. FSR 2's default quality in the program is 1.5 times a side,
so 2560x1440 for 4K if the data does not say otherwise.

## What we copy
- The plug-in's start-up runs once more on the main thread and hears "yes, a Pro" only there. `agent/pssr1.c` answers.
- In Balanced, PSSR's place is FSR 2's: FSR 2 goes off, five pictures pass, PSSR goes on. The same on the way back. The two are
  never on together, and about five pictures in between have neither.
- The plug-in's six numbers, since the Pro has them too. They are put back when QSSR goes off or another mode is chosen.

## What we do not copy, and why
- **The Pro's drawing size**: QSSR gets 1920x1080 at most. Its time follows that size: 1.4 ms for 1080p, 2.4 ms for 1440p. The
  game may draw smaller if its own smallest size allows it.
- **The Pro's device profiles**, for a graphics chip that the base PS5 does not have.
- **Errors**: the plug-in stops the game at any error of two calls. Ours never tell one; a refused picture is left out, and after
  a few QSSR switches itself off.

## How a mode change stays clean
A new mode notes the settings it finds, to put them back when it ends. If it noted ours, they would stay for good. So while QSSR
is on, the PSSR setting has our own "set" function: the game calls it first in every mode change, and we put everything
back at that moment. Photo mode notes one number even earlier; that one is corrected when it comes back.

## Backport or original
The studied copy brings its own `libScePsml`: Sony's library, which refuses a console that is not a Pro. All thirteen calls go to
us before they reach it, so a copy without it should work the same. Not tried.

## Seen on a console (31 December 2026)
- Balanced, 60 pictures a second allowed: QSSR on and off both hold 60, and the picture is extremely similar.
- With a separate payload that opens the game's own 120 Hz mode, which allows 80: mostly 63 to 80 with QSSR for ten minutes, and
  about 54 to 65 without it (only 23 seconds in all). The tester saw the same quality at a higher rate.
- Without QSSR the game draws at 50 to 66.67 % in Balanced, so FSR 2 gets 1920x1080 to 2560x1440. QSSR gets 1920x1080.
- About 250 MB stay free, and none of about 44,000 pictures was refused.

## When nothing is drawn
In a film or while loading, the engine may draw no picture for long. FSR 2 and the plug-in put their numbers back, or forget them,
only at a picture. So before PSSR goes on we wait for signs that both did: a number that we leave in the texture setting is gone,
and the plug-in's own note is clear. After a second without them FSR 2 comes back, and we try again. This part was written after the console
runs above, and is tested on a computer only.

## Open
- Shimmer from the sharper textures, and a short stutter when QSSR goes on or off.
- For a few instructions at the start the game's note says "Pro". A graphics thread that reads it just then could try something
  that only a Pro has. Very unlikely; the note is taken back at once.
