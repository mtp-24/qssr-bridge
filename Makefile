# make PS5_PAYLOAD_SDK=<ps5-payload-sdk that knows firmware 14.42, see README.md> [STAGE=0..5]
# AGENT_OPTIONS="-DNAME": a trial build; `make clean` before and after
# make test                      needs only clang and LLVM
# make test-real LIBS=<folder>   needs your own decrypted Sony libraries, see tests/README.md
# SPDX-License-Identifier: GPL-3.0-or-later
LLVM_CONFIG ?= $(firstword $(wildcard /opt/homebrew/opt/llvm/bin/llvm-config) llvm-config)
export LLVM_CONFIG
STAGE ?= 5
NAME = build/qssr-bridge$(if $(filter-out 5,$(STAGE)),-stage$(STAGE)).elf

# games/<name>/build_<version>.h gives build/agents/<name>_<version>.h
VERSIONS = $(wildcard games/*/build_*.h)
AGENTS = $(foreach v,$(VERSIONS),build/agents/$(patsubst games/%/,%,$(dir $(v)))_$(patsubst build_%.h,%,$(notdir $(v))).h)
STAND_INS = build/stand_ins.h
SOURCES = $(wildcard payload/*.c core/*.c games/*/game*.c) build/games.c build/page.c
HEADERS = $(wildcard payload/*.h core/*.h agent/*.h games/*/*.h)
WARN = -std=gnu11 -Wall -Wextra -Werror

all: $(NAME)
.PHONY: all agents test test-real clean

$(NAME): $(SOURCES) $(HEADERS) $(AGENTS) $(STAND_INS) Makefile
	@test -x "$(PS5_PAYLOAD_SDK)/bin/prospero-clang" || { echo "no PS5 SDK at '$(PS5_PAYLOAD_SDK)': run" \
	  "make PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk (see README.md, Build). 'make test' works without it."; exit 1; }
	$(PS5_PAYLOAD_SDK)/bin/prospero-clang -O2 $(WARN) $(AGENT_OPTIONS) -DSTAGE=$(STAGE) -ffunction-sections \
	  -Wl,--gc-sections -o $@ $(SOURCES) -lkernel_sys

agents: $(AGENTS) $(STAND_INS)
$(STAND_INS): agent/stand_ins.c core/qssr_library.h tools/build_stand_ins.py tools/build_agent.py
	python3 -B tools/build_stand_ins.py $@
define agent_rule
build/agents/$(1)_$(2).h: games/$(1)/agent.c games/$(1)/agent.h games/$(1)/build_$(2).h \
    $(wildcard games/$(1)/*.h agent/*) $(wildcard agent/include/*) core/qssr_library.h core/qssr_sizes.h tools/build_agent.py
	python3 tools/build_agent.py games/$(1) $(2) $$@ $(if $(filter mh_wilds,$(1)),-DQB_DYNAMIC_SIZE) $(AGENT_OPTIONS)
endef
$(foreach v,$(VERSIONS),$(eval $(call agent_rule,$(patsubst games/%/,%,$(dir $(v))),$(patsubst build_%.h,%,$(notdir $(v))))))

build/games.c: $(wildcard games/*/game*.c) tools/list_games.py
	@mkdir -p build
	python3 tools/list_games.py $@

build/page.c: payload/page.html tools/embed_page.py
	@mkdir -p build
	python3 tools/embed_page.py $< $@

test: agents build/games.c build/page.c
	sh tests/run.sh
test-real: agents build/games.c build/page.c
	AGENT_OPTIONS="$(AGENT_OPTIONS)" sh tests/real/run.sh "$(LIBS)"

clean:
	rm -rf build/agents build/stand_ins.h build/tests build/games.c build/page.c build/*.elf
