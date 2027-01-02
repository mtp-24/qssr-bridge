# Monster Hunter Wilds 01.041.040 (PPSA07862)
Addresses: `games/mh_wilds/build_01.041.040.h`. Verified on a base PS5 (FW 13.60) with SDK 13.00
`libScePsmlMfsr2b.prx` (853 imports). **Open the game after the payload is sent.**

## What the game does with PSSR
- Capcom's RE Engine calls PSSR 1 through the nine **"900" entry points** of `libScePsml`
  (`0x12a48828`..`0x12a48868`).
- `MHW_START` (`0xfbeb850`) loads module `0x137` via `sceSysmoduleLoadModule` (returns to
  `0xfbeb880`), initializes PSSR, and does not call `sceKernelIsTrinityMode`.
- On success, the caller (`0xac3526`) sets byte `[device + 0xac5] = 1`; the PSSR context lives at
  `[device + 0xae8]`.
- The RE Engine upscaler factory table (`0x1212d4ac`) keeps one active upscaler at a time:
  - Kind `0`: TAA/none (`used->object == NULL`, observed as the stock mode in Prioritize Resolution)
  - Kind `3`: FSR 1 (vtable `0x1219a4c0`, `takes_quality` at `0x1219a4d8` -> `0xfd93530`)
  - Kind `4`: FSR 2 (vtable `0x1219a600`, `takes_quality` at `0x1219a618` -> `0xfd95f90`)
  - Kind `5`: FSR 3 (vtable `0x1219a740`, `takes_quality` at `0x1219a758` -> `0xfda0620`)
  - Kind `10`: PSSR 1 (vtable `0x1219af50`, `takes_quality` at `0x1219af68` -> `0xfda85f0`)
- Switching upscalers (`0xfda7170`) zeros `[used + 0x10]` (quality index), which would draw full
  3840x2160 until the next frame unless intercepted in the upscaler's `takes_quality` vtable slot.
- PSSR quality table (`0x1212d4d0`): 1..6 = `0.8333, 0.6667, 0.6, 0.5, 0.4, 0.3333` (`4` = 1080p,
  `5` = 864p, `6` = 720p). FSR 1 quality table (`0x1212d488`): 1..5 = `0.7692, 0.6667, 0.5882, 0.5,
  0.3333`.
- RE Engine sets output dimensions at `[device + 0x5c4]` (`3840.0f`) and `[device + 0x5c8]`
  (`2160.0f`) even on a 1440p HDMI output; the console display engine downscales from 4K.
- On base PS5, the game uses the shared direct-memory pool path (`MHW_SHARED_POOL` at `0x18e364a8`
  is `1`, 12,186 MB pool), sized at `0x97e361` (`sub rax, rbx; and rax, ~0x3fffff`).

## What we copy
- Re-run `MHW_START` once (returning 0 for module `0x137`), set `[device + 0xac5] = 1` and
  `used->may[10] = 1`.
- Accept stock kind `0` (TAA/none, allowing `used->object == NULL`) as well as FSR 1/2/3 (`3/4/5`).
- Save the game's active `asked->kind`, `asked->on`, and `used->scale` before switching
  `asked->kind = 10` (`MHW_KIND_PSSR`), `asked->on = 1`.
- Hook `takes_quality` on PSSR (`0x1219af68`) to apply the player's selected size (`864`, `1080`,
  or `720`), and on FSR 1/2/3 to restore the saved `orig_scale` when switching back so no full-4K
  frame is drawn during the transition.
- In `early`, patch the 9 bytes at `0x97e361` (`sub rax, rbx; and rax, ~0x3fffff` ->
  `sub rax, rbx; sub rax, 0x5000000`) to leave **80 MB** free from the 12,186 MB shared pool (staying
  2 MB aligned), then restore the stock bytes immediately after renderer init.
- Optional `QB_DYNAMIC_SIZE` support (enabled for `mh_wilds` only in `Makefile`, leaving `gta6`
  unchanged) sets `qb.runtime_size` to `2560x1440` if `[device + 0x5c4/0x5c8]` ever reports 1440p,
  otherwise `3840x2160`.

## Console verification
- Base PS5 (FW 13.60), `PPSA07862` `01.041.040`, SDK 13.00 `libScePsmlMfsr2b.prx`:
  - Shared pool reserves **80 MB** free; stock bytes restored cleanly after boot.
  - Runs at **1536x864 -> 3840x2160** (`quality = 5`) by default; selectable `864p`, `1080p`, or
    `720p` via `L3 + D-pad Right`.
  - Measured **8,057+ frames**, **0 refused**, **~58–60 FPS** uncapped in Prioritize Resolution mode
    with clean live toggling via `L3 + D-pad Left`.
