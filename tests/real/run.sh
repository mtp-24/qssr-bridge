#!/bin/sh
# Everything against the real libraries. usage: run.sh <folder with them>, on a Mac
# SPDX-License-Identifier: GPL-3.0-or-later
cd "$(dirname "$0")/../.." || exit 1
LIBS=$1
[ -f "$LIBS/libScePsmlMfsr2b.prx" ] || { echo "SKIPPED: no libraries, see tests/README.md"; exit 0; }
T=build/tests
mkdir -p $T
CC="clang -arch x86_64 -mavx2 -O1 -std=gnu11 -Wno-everything $AGENT_OPTIONS"
$CC -DQB_FOLDER='"."' -o $T/session tests/real/session.c tests/real/console_libs.c core/*.c \
  games/*/game*.c build/games.c payload/session.c payload/thread.c payload/hooks.c payload/memory.c \
  payload/marker.c payload/menu.c payload/new_version.c payload/search.c payload/settings.c payload/store.c payload/agc.c payload/program.c -lm || exit 1
$CC -o $T/frames tests/real/frames.c tests/real/console_libs.c core/*.c games/*/game*.c payload/memory.c \
  payload/agc.c -lm || exit 1
# the look at a new firmware, at the real libraries
$CC -fsanitize=address,undefined -o $T/firmware tests/real/firmware.c core/*.c payload/firmware_check.c payload/agc.c payload/memory.c || exit 1
$T/firmware "$LIBS" || exit 1
GAMES="gta6 ff7r sh2 sh2-107 stellar pragmata"
for g in $GAMES; do
  for m in agent direct; do $T/frames "$LIBS" $g $m $T/frames-$g-$m || exit 1; done
  cmp $T/frames-$g-agent $T/frames-$g-direct || { echo "FAIL $g: other commands than the library's own"; exit 1; }
  echo "ok   $g: the library's own commands, word for word"
done
# the same again in games that bring another build of libSceAgc
OTHER=$LIBS/backport/libSceAgc.sprx
if [ -f "$OTHER" ]; then
  for g in $GAMES; do
    for m in agent direct; do
      OTHER_AGC=$OTHER $T/frames "$LIBS" $g $m $T/frames-$g-$m-other || exit 1
    done
    cmp $T/frames-$g-agent-other $T/frames-$g-direct-other || { echo "FAIL $g: other commands with the other libSceAgc"; exit 1; }
    echo "ok   $g: the same with the other libSceAgc"
  done
else
  echo "SKIPPED: no backport/libSceAgc.sprx, see tests/README.md"
fi
LIBS=$(cd "$LIBS" && pwd)
export LIBS T
# Older firmwares: the console lacks functions and ours stand in for them (QB_STAND_IN_...). Other files with
# QSSR's library, other builds of libSceAgc. The commands stay the library's own; two at a time, they are many.
$CC -o $T/stand_ins tests/real/stand_ins.c || exit 1
$T/stand_ins "$LIBS/libSceLibcInternal.sprx" || exit 1
clang -O2 -Wall -Werror -fsanitize=address,undefined -o $T/altered tests/real/altered.c core/*.c || exit 1
ls "$LIBS/libScePsmlMfsr2b.prx" "$LIBS"/qssr/* 2>/dev/null | xargs -P 8 -L 1 $T/altered > $T/altered.log 2>&1 ||
  { grep -m9 -E "FAIL|ERROR|error" $T/altered.log; exit 1; }
cat $T/altered.log
if LACKS=3 $T/frames "$LIBS" gta6 agent $T/frames-lacking 2>&1 | grep -q "which this console lacks"; then
  echo "ok   without the stand-ins a missing function is noticed"
else
  echo "FAIL a missing function is not noticed"; exit 1
fi
{ for g in $GAMES; do
    echo "$g 7 $LIBS/libScePsmlMfsr2b.prx $LIBS/libSceAgc.sprx"
    for q in "$LIBS"/qssr/*; do [ -f "$q" ] && for m in 0 1 3 7; do echo "$g $m $q $LIBS/libSceAgc.sprx"; done; done
    for a in "$LIBS"/agc/*; do [ -f "$a" ] && echo "$g 7 $LIBS/libScePsmlMfsr2b.prx $a"; done
  done; } > $T/older.txt
rm -f $T/older-*
xargs -P "${JOBS:-12}" -L 1 sh -c 'export LACKS=$1 STAND_INS=$1 QSSR_FILE=$2 OTHER_AGC=$3
  t=$T/older-$0-$1-$(basename "$2")-$(basename "$3")
  for m in agent direct; do $T/frames "$LIBS" $0 $m $t-$m > $t-$m.log 2>&1 || echo "FAIL $t $m"; done
  cat $t-agent.log $t-direct.log | grep FAIL
  cmp $t-agent $t-direct || echo "FAIL $t: other commands than the library itself"
  case $3 in */agc/*) ;; *) cmp $t-agent $T/frames-$0-agent || echo "FAIL $t: other commands than the first file";; esac
  rm -f $t-agent $t-direct; echo done' < $T/older.txt > $T/older.log 2>&1
if grep -E "FAIL|differ" $T/older.log; then exit 1; fi
echo "ok   $(grep -c done $T/older.log) mixtures of files, graphics libraries and missing functions: the same commands"
rm -rf $T/run
mkdir -p $T/run
# reads "game scenario number" lines; each run has its own folder, with its own marker and copy
run_all() {
  xargs -P "${JOBS:-12}" -L 1 sh -c 'd=$T/run/$0-$1-$2
    mkdir -p "$d"
    ln -sf "${QSSR_FILE:-$LIBS/libScePsmlMfsr2b.prx}" "$d/libScePsmlMfsr2b.prx"
    (cd "$d" && ../../session "$LIBS" "$0" "$1" "$2") > "$d.log" 2>&1 || echo "FAILED" >> "$d.log"'
}
for g in $GAMES; do
  for s in all other-version other-imports own-qssr other-mod used-spare no-look no-controller no-thread slow-thread no-mount \
    refused-library stuck-load no-memory small-stack crash trip flaky blind left-mount our-qssr no-sdk other-agc sharpness; do echo $g $s 0; done
  echo $g new-firmware 0
  echo $g old-graphics 0
  case $g in pragmata) ;; *) echo $g all other-region;; esac
  case $g in pragmata) ;; *) echo $g second-agc 0;; esac
  for n in 0 1 2 3 4 5; do echo $g stage $n; done
  [ $g = gta6 ] && for s in "new-version 0" "late 0" "late-scales 0" "late-cached 0" "rollback 0" "cached 0" \
    "cached 1"; do echo $g $s; done
done | run_all
[ -f "$LIBS/backport/libSceAgc.sprx" ] && for g in $GAMES; do echo $g all other-library; done | run_all
# an older firmware: with each file, the whole payload
n=0
for q in "$LIBS/libScePsmlMfsr2b.prx" "$LIBS"/qssr/*; do
  [ -f "$q" ] || continue
  n=$((n + 1))
  for g in $GAMES; do for s in all sharpness closed-early; do echo $g $s 9$n; done; done | LACKS=7 STAND_INS=7 QSSR_FILE=$q run_all
done
# Silent Hill 2 as it was sold: a backport is the usual case above
for g in sh2 sh2-107; do echo $g all original; done | run_all
# and when the list of what it has loaded can't be read at first, or is not complete
for g in sh2 sh2-107; do echo $g changing-look 0; done | run_all
# and when its options change what QSSR needs
for s in game-off game-on other-mode stubborn off-and-mode mode-while-off on-and-mode early-on \
  mode-then-on two-modes; do echo sh2 $s 0; echo sh2-107 $s 0; done | run_all
# Stellar Blade: its graphics modes, photo mode, a setting that is locked, any order at any moment,
# and each place in its code that must be as expected
{ for s in modes photo off-elsewhere graphic-first break-in locked film break-in-leaving plain-textures; do echo stellar $s 0; done
  for n in 0 1 2 3 4 5 6 7; do echo stellar random $n; done
  for n in 0 1 2 3 4 5 6 7 8 9 10 11; do echo stellar other-code $n; done; } | run_all
# Pragmata: its options, an output that is not 4K, films, no GPU programs for PSSR, any order, its
# memory, and each place in its code that must be as expected
{ for s in options not-4k film no-shaders cached late late-cached; do echo pragmata $s 0; done
  for n in 0 1 2 3 4 5 6 7; do echo pragmata random $n; done
  for n in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do echo pragmata other-code $n; done; } | run_all
# one game after another without sending the payload again: every pair, also the same one twice
for a in $GAMES; do for b in $GAMES; do echo $a,$b chain 0; done; done | run_all
# the sharpness chosen in one game: kept for that one, not for the next
for a in $GAMES; do for b in $GAMES; do
  [ ${a%-107} = ${b%-107} ] && echo $a:sharpness,$b:kept chain 0 || # two versions are one game
    echo $a:sharpness,$b:not-kept,$a:kept chain 0
done; done | run_all
# the drawing sizes, and the one chosen is there at the next start
for g in gta6 pragmata; do echo $g sizes 0; echo $g:sizes,$g:kept-size chain 0; done | run_all
for s in many-sizes quick-sizes wobble; do echo gta6 $s 0; done | run_all
echo gta6:to-stock,gta6:kept-stock chain 0 | run_all
# a game whose libraries are too old is not prepared a second time, until they are new enough
for g in gta6 pragmata; do echo $g:closed-in-check,$g chain 0; echo $g:unsure,$g chain 0; done | run_all
echo pragmata:old-graphics,gta6:used-spare chain 0 | run_all
for g in gta6 pragmata; do echo $g:old-graphics,$g:old-graphics,$g:now-suits,$g chain 0; done | run_all
echo pragmata wobble 0 | run_all
# the settings page
for g in $GAMES; do echo $g page 0; echo $g page-early 0; echo $g page-first 0; echo $g:page-last,$g:stays-off chain 0; done | run_all
for c in gta6,ff7r ff7r,sh2 sh2,stellar stellar,gta6; do echo ${c%,*}:page-last,${c#*,}:page-next chain 0; done | run_all
# switched off by the button: it starts off the next time, and another game does not
for g in $GAMES; do echo $g:left-off,$g:stays-off chain 0; done | run_all
echo gta6:left-off,ff7r,gta6:stays-off chain 0 | run_all
for g in $GAMES; do echo $g:no-buttons,$g:still-none chain 0; done | run_all
# a version nobody has added, opened twice, and then one we know
echo gta6:new-version,gta6:new-version,gta6 chain 0 | run_all
# a refusal in between, and three or more in a row
for c in gta6:other-version,ff7r ff7r:other-version,sh2 sh2:other-version,sh2-107 sh2-107:other-version,gta6 \
  gta6,sh2:other-imports,ff7r ff7r,gta6:other-mod,sh2-107 sh2,ff7r:other-mod,gta6 sh2-107,gta6:no-controller,gta6 \
  gta6,ff7r,sh2 sh2-107,gta6,ff7r ff7r,sh2,gta6 gta6,sh2,sh2-107,ff7r,gta6 stellar:other-version,ff7r \
  gta6,stellar:other-imports,stellar stellar,sh2,stellar \
  pragmata:other-version,gta6,pragmata; do echo $c chain 0; done | run_all
# every write into the game fails once, then: this one and all after it
for g in $GAMES; do
  n=$(sed -n 's/^ *\([0-9]*\) writes.*/\1/p' $T/run/$g-all-0.log)
  for s in fail-once fail-on closed-early; do
    for i in $(seq 1 "${n:-1}"); do echo $g $s $i; done
  done
done | run_all
echo "$(cat $T/run/*.log | grep -c '^ok') checks passed"
if grep -l '^FAIL' $T/run/*.log; then
  grep -h '^FAIL ' $T/run/*.log | sort | uniq -c
  exit 1
fi
echo "all passed"
