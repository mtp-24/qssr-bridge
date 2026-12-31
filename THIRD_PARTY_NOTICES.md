# Whose work this builds on

| What | From | Licence |
|---|---|---|
| Signing the library copy (`core/fself.c`) | a port of `make_fself.py` in ps5-payload-sdk, by John Törnblom | GPL-3.0-or-later |
| Everything the payload does on the console | ps5-payload-sdk, by John Törnblom | GPL-3.0-or-later |
| Starting a thread in a game through one import, without attaching (`payload/thread.c`; the idea, no code) | nexHEN and NineS | GPL-3.0 |
| Showing a folder to a running game by a read-only mount (`payload/mount.c`) | DOAX3VR2's `mount_libs` | GPL-3.0 |
| The ten places of GTA 6's pool size (`games/gta6/build_01.002.001.h`) | ps5-mvfg | GPL-3.0 |
| Answering a settings page from the payload's own waits, and finding the console's address without sending anything (`payload/web.c`) | FGNG's `loader/web.c` | GPL-3.0-or-later |
| Which three functions older firmwares lack and what they do, and the QSSR build of SDK 12.00 (`agent/stand_ins.c`: the idea, written anew) | VI.QSSR by Clippy95, and its backport by rdmrocha | GPL-3.0 |
| Telling a crash from a normal end by the console's crash folder (`payload/process.c`; the idea) | Leonida Enhanced | none stated: only the idea, no code |

Nothing of Sony's or of a game's is in this repository: only facts such as names, offsets and sizes.
