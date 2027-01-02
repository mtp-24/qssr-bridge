# Resident Evil Requiem

The experimental profile uses the supplied PS5 backport eboot with 780 imports and the reported
identity PPSA31246, version 01.200.000. The package metadata was unavailable. The payload checks
the matching program before installing the hooks. No Requiem build has run on a console.

QSSR starts off. On a base PS5, load a save with 4K output and the game's FSR 1 path active, then
switch QSSR on with L3 + D-pad Left or the settings page. The test profile uses 1080p input and
4K output. Switch it off and check that the original mode and quality return. If it switches off
by itself or the picture changes unexpectedly, send a report from the settings page.

## Engine code and data

The Pragmata fingerprints led to these routines in Requiem. Disassembly of the Requiem eboot
confirmed their roles and resolved the related data references.

| Pragmata name | Requiem offset | Evidence in Requiem |
|---|---:|---|
| `PG_START` | `0x0a9c8920` | PSSR start-up. Its caller sets the device's `+0x845` byte on success at `0x0052d52d`. |
| `PG_ASKS_MODULE` | `0x0a9c8950` | Return address of the call at `0x0a9c894b`, through the stub at `0x0ae4aad0` to the `sceSysmoduleLoadModule` slot. |
| `PG_PSSR_TAKES` | `0x0aa557d0` | Takes PSSR quality. Writes the quality to the upscaler's `+0x84` field at `0x0aa55820`. |
| `PG_FSR1_TAKES` | `0x0aa3de70` | Takes FSR 1 quality. Reads the engine's quality field at `0x0aa3deb3`. |
| `PG_UPSCALING` | `0x0fd0c3e0` | Loaded at `0x04536e39` into the object whose update at `0x009bc3a0` reads the requested kind and enable flag. |
| `PG_RENDERER` | `0x0fd0c4e0` | The read at `0x04536f10` follows `+0x20` and `+0x08` to the device, then reads its PSSR-ready byte at `+0x845`. |
| `PG_PSSR_TAKES_AT` | `0x0c4ea190` | A relative ELF relocation has addend `0x0aa557d0`. |
| `PG_FSR1_TAKES_AT` | `0x0c4e9270` | A relative ELF relocation has addend `0x0aa3de70`. |
| `PG_BUDGET_AT` | `0x00531f5a` | The 18-byte memory budget hand-off. Its RIP-relative load targets `0x0ff65800`. |
| `PG_POOL` | `0x0ff457d0` | The allocator takes this slot's address at `0x005310d8` and reads the pointer back at `0x005310fe`. |
| `PG_SHARED_POOL` | `0x0fe204c8` | The branch at `0x00531d15` checks this byte before reading the shared budget at `0x0fe204b8`. |

The table slots get their pointers when ELF relocations are applied. The relocation records give
both addresses even when the raw slots contain zero. The PSSR availability table at `0x04536e60`
uses kind 10 for the PSSR-ready check. The path at `0x02454e44` checks for FSR 1 as kind 3.

## Imports and starter

`tools/imports.py` reports 780 imports. The nine `libScePsml` NIDs appear in exactly the order
expected by `PSSR1_HOOKS_1100`.

| Entry | Offset |
|---|---:|
| `sceSysmoduleLoadModule` | `0x0c9c1fd0` |
| `sceKernelIsTrinityMode` | `0x0c9c24b0` |
| `scePadReadState` | `0x0c9c2af0` |
| First PSSR import | `0x0c9c3610` |
| Starter space suggested by the writable segment boundary | `0x0ffb27c0` |

The stock byte checks can anchor the PSSR module call at `0x0a9c894b`, the device context access
at `0x0a9d081a`, and the engine's requested and active fields at `0x009bc3dc`, `0x009bc3e4`,
`0x009bc3f7`, and `0x009bc411`. The profile leaves the game’s startup memory budget unchanged.

## Game-specific switching

- Requiem's graphics menu sets the upscaler request and its quality. The handler
  installed at `0x0712cdef` points to `0x07131d00`, which writes the requested kind after checking
  the engine's availability array. The wrapper at `0x080b3a50` passes the upscaling global to the
  separate enable setter at `0x04e7de60`. The engine update at `0x009bc3a0` is called from
  `0x0019eae7` with the active object from `0x0fef7460`. The candidate global `0x0fd10b88`
  matches several Pragmata accessor patterns. The agent uses the engine's live request, whose
  link to the active object can be checked directly. The Pragmata requester is not used by it.
- At `0x009bc3ca`, the active object's policy flag picks between the live request and the console
  mode in the renderer's `+0x1950` object. During a switch the agent preserves the original live
  request, policy flag and quality. A change to the console mode or quality gives that policy
  back control. In the ordinary FSR 1 path, the FSR 1 hook fills in the saved quality if the engine
  has just reset it to zero. The agent edits no persistent options.
- PSSR quality 4 uses the 0.5 scale at `0x0c47edc8`, read by the code at `0x0aa55f0f`. The
  profile uses the free memory the game leaves. If that is insufficient, QSSR gives its memory
  error and stays off. Console testing still needs to confirm that headroom, the controller-read
  rate, frame output and the return to stock during in-game graphics changes.
