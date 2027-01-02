# Contributing

Most games here can't be tried by everybody, so a change must show **what was checked, how, and by whom**. A maintainer without
the game has only that to go by.

## Never include
- Files of Sony's or of a game: no libraries, programs, dumps, keys, shaders or packages, whole or in part.
- Code or listings from them, also in issues, comments and pictures. Names, offsets, sizes and a few bytes to recognise a
  place by are fine.
- Links to any of these.

## A new game, version or region
Follow [docs/ADD-A-GAME.md](docs/ADD-A-GAME.md). Work without a console is welcome: say clearly that it has not run on one, and the
README will say "untested". If a game has marks, its report may provide the addresses needed for a further version.
See "Help with a new version of a game" there. The pull request asks for:
- game, version and title id
- where each address comes from: a note beside it in `build_<version>.h`, such as "import slot, tools/imports.py" or "read
  in the function that ..."; and whether it was seen on a console
- what the game does with PSSR on a Pro, what you copied, what not and why: the game's page in `docs/`
- the output of `make test`, and of `make test-real` if you have the libraries
- from a console: the whole `/data/qssr-bridge/log.txt`, the stage reached, and pictures of the same place with QSSR on and off

Nothing goes from "untested" to "runs" in the README without a log and somebody's name for it.

## You only tried a game
That helps too: open an issue with "A game's result".

## Code
- Only QSSR: no frame rate options, fixes or tweaks.
- C11, `.clang-format`, 100 columns, short functions, plain English comments that say why.
- `make test` must pass. A new check comes with a try that it fails when it should.
- Your work is under GPL-3.0-or-later. If it builds on somebody else's, add that to
  [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
