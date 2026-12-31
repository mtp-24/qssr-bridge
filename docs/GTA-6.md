# GTA 6 01.002.001 (PPSA38500)
Addresses: `games/gta6/build_01.002.001.h`.

## What the game does with PSSR
- It has an engine of its own and picks one upscaler at its start: PSSR 2 on a Pro, its own on a base console. Only the
  chosen one runs.
- The Pro's step makes the picture with PSSR and then makes an extra layer (the game's "TAA2") in passes of its own. The base
  console's upscaler makes both in one.
- "Is this a Pro?" is asked, or the kept answer read, in more than a hundred places, for much more than the upscaler.

## What we copy
- QSSR runs in the place of the base console's upscaler, not on top of it. If anything about a frame is odd, the game's
  upscaler makes that same picture.
- The extra layer comes after QSSR, with the Pro's steps in the Pro's order (`layer.h`). With QSSR off it is made the same way.
- What the game's upscaler leaves behind for the next frame is done as it does it: the two images change places, the camera's
  shift moves on.

## What we do not copy, and why
- The game is never told that it runs on a Pro: too much else depends on that. The Pro's own upscaler step can't be called
  either, since it leaves at once without that answer.
- The game starts at 1920x1080, and QSSR makes 3840x2160. The function that sets this is changed while the game starts. Once our
  hook answers in its place, or if QSSR stays off, its own bytes go back.

## Drawing sizes
The player chooses with L3 + D-pad Right:

| Drawn | Finished | Texture bias, log2(drawn / finished) |
|---|---|---|
| 1920x1080 | 3840x2160 by QSSR | -1 |
| 1600x900 | the same | -1.26 |
| 1280x720 | the same | -1.58 |
| 2560x1440 | 2560x1440 by the game's upscaler, as without us | the game's own |

- The Pro takes a bias of -2.
- A change makes the game create all its images again, as its own settings do. Others saw a freeze after about 18 of these in
  one session, so we stop at 12; what the game does by itself is not counted. A saved size other than 1080p uses one at each start.
- The change waits about a second after the last press. For some pictures the images still have the old size, so the code
  goes by the size a picture has (`size_of`), never by the one wanted.

On a console all four sizes worked, from the page and with the buttons, and the last one was back after the game was opened
again. In readings of a few seconds, 1080p, 900p and 720p were about equally fast.

## When the game stands still
While a menu or the map is open the game makes no new picture and asks its upscaler for "the same picture again". By then
the finished image has been drawn over, so doing nothing showed coloured garbage as the map opened. So each of QSSR's
pictures is copied to where the game's own upscaler keeps its last one, and the game puts that back. Checked on a PS5 in
January 2027 at 1080p and 720p, from the touchpad and the pause menu, and at 1080p also in Focus.

## Memory
The game leaves about 1 MB free, so its graphics pool is made 80 MB smaller at its start. QSSR needs 48 MB of that. This
is why the payload must be there before the game.

## Heat haze
One image that nothing ever writes holds old data at this size. It is cleared once after the game makes its images.

## Trial builds
Run `make clean` before and after. `AGENT_OPTIONS=-DGTA6_LARGE`: QSSR works at 2720x1536, as before 31 December, pool 112 MB smaller.
`-DGTA6_NO_LAYER`: the extra layer is ignored after QSSR.

## Seen on a console (December 2026)
1080p in and 4K out, no frame refused. Counted on the running game: one upscaler for each picture, QSSR when on
and the game's own when off. Focus looks right.

On 31 December, with QSSR working at 1920x1080 (81 MB free, no frame refused): switched back and forth in one session, 35 to 39
pictures a second with QSSR and 34 to 37 without, 2 to 3 more with QSSR each time. Most of these stretches were only a few seconds.
The picture looks comparable to the tester. Before, at 2720x1536, the speed was about the same on and off.

## Open
- The payload sent again into a game that already has QSSR says "too late", not "already in this game".
- If the game asks for its size in the very moment it is changed, that start is refused as too late: open the game again.
- After a crash the console may keep the changed code in its file cache. The next start with the payload notices and tidies
  up. A restart of the console clears it too.

## Against the stock game (31 December 2026)

One spot, standing still, the PS5's own picture count, one stretch of each with a one-off build that
switches live: stock (drawn at 1440p, limit lifted to 60) 32 pictures a second over 27 samples
(31 to 34); QSSR (1080p to 4K) 37 over 20 samples (34 to 40). The picture was judged slightly softer
than stock. Not repeated in other places.

Trial builds in the same spot (900p's second round was in another area), each compared with stock just before or after a switch:

| Drawn, finished | QSSR | Stock then | Gain | Judged |
|---|---|---|---|---|
| 1080p, 4K | 37 | 32 | 14 % | slightly softer |
| 900p, 4K (inner size 1600x904) | 41 to 42, twice | 34, twice | 23 % | soft, much better than 720p |
| 720p, 4K | 36 before, 40 after | 32 | about 19 % | too soft |

900p gave 31 to 47 over five minutes, 39 on average, partly while moving to that other area. The
scene also changes by itself, so only figures next to a switch compare.
