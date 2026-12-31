# Tests

`make test` needs a Mac, clang and LLVM. It checks the repository, every game's description (`games.c`: a slip there would hide
a game or show only on a console), and the parts that need no Sony file.
`web.py` asks the settings page's server everything a good, a bad and a broken visitor would. To look at the page:
`build/tests/web PPSA38500`, then `http://127.0.0.1:18716`.

`make test-real LIBS=<folder>` runs on a Mac (Intel, or Apple silicon with Rosetta). The folder holds your own decrypted
files of firmware 14.42 and of a game that comes with QSSR: `libScePsmlMfsr2b.prx`, `libSceAgc.sprx`, `libSceAgcDriver.sprx` and
`libSceLibcInternal.sprx`. Never add them to the repository.
A backport's own `libSceAgc.sprx`, if you have one, goes into the subfolder `backport`: everything then also runs with it.
Other copies of QSSR's library go into `qssr`, more graphics libraries into `agc`: each is tried with each game, with and without
the three functions older firmwares lack.
- `frames.c`: our agents' GPU commands against those of the library called directly, word for word.
- `session.c`: the whole payload against a pretend game with the real library in it. Every write into the game is made to
  fail once, and then from there on, and the game is closed at every step. A `chain` opens several games one after the other
  without sending the payload again: every pair, some with a refused game in between.

- `stand_ins.c`: our own versions of those three functions against the console's.
- `firmware.c`: the look at a new firmware, at the real libraries. A folder with another firmware's three graphics files
  shows whether QSSR has all it needs there: `build/tests/firmware <folder>`.

What no test here can show: that the picture is right, the speed, and how the console's own memory rules behave.
