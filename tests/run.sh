#!/bin/sh
# The tests that need no Sony file. SPDX-License-Identifier: GPL-3.0-or-later
cd "$(dirname "$0")/.." || exit 1
mkdir -p build/tests
python3 tools/lint.py || exit 1
${CC:-clang} -O1 -g -fsanitize=address,undefined -std=gnu11 -Wall -Wextra -Werror \
  -DQB_FOLDER='"build/tests"' -o build/tests/basic tests/basic.c core/*.c agent/command_check.c payload/memory.c \
  payload/hooks.c payload/marker.c payload/agc.c payload/program.c payload/settings.c || exit 1
build/tests/basic || exit 1
# looking for a game's places in a version nobody has added yet
${CC:-clang} -O1 -g -fsanitize=address,undefined -std=gnu11 -Wall -Wextra -Werror \
  -o build/tests/search tests/search.c payload/search.c || exit 1
build/tests/search || exit 1
${CC:-clang} -O1 -g -fsanitize=address,undefined -std=gnu11 -Wall -Wextra -Werror \
  -o build/tests/new_version tests/new_version.c payload/new_version.c payload/search.c payload/map.c || exit 1
build/tests/new_version || exit 1
# a firmware nobody has tried yet
${CC:-clang} -O1 -g -fsanitize=address,undefined -std=gnu11 -Wall -Wextra -Werror \
  -DQB_FOLDER='"build/tests"' -o build/tests/firmware tests/firmware.c payload/firmware.c || exit 1
build/tests/firmware || exit 1
# every game's payload side
${CC:-clang} -O1 -g -fsanitize=address,undefined -std=gnu11 -Wall -Wextra -Werror \
  -o build/tests/games tests/games.c games/*/game*.c build/games.c payload/memory.c || exit 1
build/tests/games || exit 1
# Requiem's control of the engine request and its return to the game's selected upscaler
${CC:-clang} -O1 -g -fsanitize=address,undefined -std=gnu11 -Wall -Wextra -Werror \
  -o build/tests/requiem tests/requiem.c || exit 1
build/tests/requiem || exit 1
# the settings page, over the network of this computer
${CC:-clang} -O1 -g -fsanitize=address,undefined -std=gnu11 -Wall -Wextra -Werror -DWEB_PORT=18716 \
  -DQB_FOLDER='"build/tests"' -o build/tests/web tests/web.c payload/web.c payload/menu.c payload/settings.c \
  payload/log.c payload/memory.c games/*/game*.c build/games.c build/page.c || exit 1
python3 tests/web.py build/tests/web 18716 build/tests/settings.txt &
WEB=$!
# the starter is code for the console's processor: x86-64
${CC:-clang} -arch x86_64 -O1 -g -std=gnu11 -Ipayload -Icore -Iagent -o build/tests/starter tests/starter.c \
  payload/thread.c payload/memory.c || exit 1
# On a Mac with Apple's chip Rosetta runs this, and now and then stops at a check of its own, since code
# and data share a page here. Only that is tried again; anything else is a failure.
for try in 1 2 3 4 5; do
  build/tests/starter 100 > build/tests/starter.log 2>&1 && break
  grep -q "TranslationCacheJit" build/tests/starter.log || { cat build/tests/starter.log; exit 1; }
  [ $try = 5 ] && { echo "FAIL Rosetta stopped five times"; exit 1; }
done
cat build/tests/starter.log
wait $WEB || exit 1
