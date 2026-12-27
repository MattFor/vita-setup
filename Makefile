VERSION := 1.0.0
TITLE_ID := VSET00001
# The console takes 01.23 for 1.2.3. shortcut: one digit for each of the last two, change it before a version 1.10.
APP_VER := $(shell printf '%02d.%s%s' $(subst ., ,$(VERSION)))

BUILD ?= build
PYTHON ?= python3
HOSTCC ?= clang
TOOL = $(or $(VITASDK),$(error Set VITASDK to the folder of the VitaSDK))/bin
CC = $(TOOL)/arm-vita-eabi-gcc

WARN := -std=gnu11 -Wall -Wextra -Werror
CFLAGS := $(WARN) -O2 -mthumb -ffunction-sections -fdata-sections -DVERSION='"$(VERSION)"'
LIBS := -lSceAppUtil_stub -lSceCtrl_stub -lSceDisplay_stub -lScePower_stub -lSceRtc_stub -lSceShellSvc_stub -lm
SRC := src/config.c src/sha256.c src/setup.c src/draw.c src/app.c
HEADERS := $(wildcard src/*.h) assets/font.bin
PLUGINS := vitacompanion_kernel.skprx vitacompanion.suprx vitastream.skprx

all: vpk

vpk: $(BUILD)/vita-setup.vpk

$(BUILD):
	mkdir -p $@

$(BUILD)/pins.c: plugins.lock.json tools/plugins.py | $(BUILD)
	$(PYTHON) tools/plugins.py header > $@.new && mv $@.new $@

$(BUILD)/plugins: plugins.lock.json tools/plugins.py | $(BUILD)
	$(PYTHON) tools/plugins.py fetch $@ && touch $@

$(BUILD)/vitastream-source.txt: plugins.lock.json tools/plugins.py | $(BUILD)
	$(PYTHON) tools/plugins.py notice > $@

$(BUILD)/vita-setup.elf: $(SRC) src/files.c src/main.c $(HEADERS) $(BUILD)/pins.c tools/room.ld
	$(CC) $(CFLAGS) -Isrc -Wl,-q,--gc-sections,-T,tools/room.ld $(SRC) src/files.c src/main.c $(BUILD)/pins.c $(LIBS) -o $@
	$(TOOL)/arm-vita-eabi-strip -g $@

$(BUILD)/eboot.bin: $(BUILD)/vita-setup.elf
	$(TOOL)/vita-elf-create $< $(BUILD)/vita-setup.velf
	$(TOOL)/vita-make-fself -c $(BUILD)/vita-setup.velf $@

$(BUILD)/param.sfo: Makefile | $(BUILD)
	$(TOOL)/vita-mksfoex -s TITLE_ID=$(TITLE_ID) -s APP_VER=$(APP_VER) 'Vita Setup' $@

$(BUILD)/vita-setup.vpk: $(BUILD)/eboot.bin $(BUILD)/param.sfo $(BUILD)/plugins $(BUILD)/vitastream-source.txt tools/pack.py LICENSE $(shell find sce_sys licences -type f)
	$(PYTHON) tools/pack.py $@ eboot.bin=$(BUILD)/eboot.bin sce_sys/param.sfo=$(BUILD)/param.sfo sce_sys=sce_sys \
		$(foreach name,$(PLUGINS),plugins/$(name)=$(BUILD)/plugins/$(name)) licences=licences \
		licences/vitastream-source.txt=$(BUILD)/vitastream-source.txt licences/vita-setup.txt=LICENSE

# Each test runs by itself, so `make -j4 test` runs them at the same time.
STORIES := 0 1 2 3 4 5 6 7 8 rest random
FUZZ_SECONDS ?= 45
RANDOM_SECONDS ?= 45
HOST := $(HOSTCC) $(WARN) -g -fsanitize=address,undefined -Itests/taihen-parser
PARSER := $(wildcard tests/taihen-parser/*.c)
TEST_DEPS := $(SRC) $(HEADERS) $(wildcard tests/*.c tests/*.h) $(PARSER)

test: $(STORIES:%=test-setup-%) test-config test-files test-screens test-check-config

$(BUILD)/test-setup: $(TEST_DEPS) | $(BUILD)
	$(HOST) -O2 tests/test-setup.c src/config.c src/sha256.c src/setup.c $(PARSER) -o $@

$(BUILD)/test-config: $(TEST_DEPS) | $(BUILD)
	$(HOST) -O1 -fsanitize=fuzzer tests/fuzz-config.c src/config.c $(PARSER) -o $@

$(BUILD)/screens: $(TEST_DEPS) | $(BUILD)
	$(HOST) -O1 -Wno-unused-function -DVERSION='"$(VERSION)"' -Wl,--wrap=draw_text,--wrap=draw_paragraph tests/screens.c $(SRC) -lm -o $@

$(BUILD)/test-files: $(TEST_DEPS) $(wildcard tests/psp2/io/*.h) | $(BUILD)
	$(HOST) -O1 -Itests tests/test-files.c src/files.c -o $@

$(BUILD)/config-lines: $(TEST_DEPS) | $(BUILD)
	$(HOST) -O1 tests/config-lines.c src/config.c -o $@

test-setup-%: $(BUILD)/test-setup
	$< $* $(RANDOM_SECONDS)

test-config: $(BUILD)/test-config
	mkdir -p $(BUILD)/corpus
	$< -max_total_time=$(FUZZ_SECONDS) -max_len=600 -print_final_stats=1 -verbosity=0 -artifact_prefix=$(BUILD)/ $(BUILD)/corpus

test-files: $(BUILD)/test-files
	$<

test-screens: $(BUILD)/screens
	mkdir -p $(BUILD)/pictures
	$< $(BUILD)/pictures

# VITA: the program `vita` of vita-driver, which has a checker of its own for config.txt.
test-check-config: $(BUILD)/config-lines
	$(if $(VITA),$(PYTHON) tests/check-config.py $(VITA) $<,@echo 'check-config: left out, VITA is not set')

clean:
	rm -rf $(BUILD)

.PHONY: all vpk test test-config test-files test-screens test-check-config clean
.DELETE_ON_ERROR:
