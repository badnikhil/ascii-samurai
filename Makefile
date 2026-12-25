# ascii-samurai engine core. C99 + SDL2 (window, input, GL context) + OpenGL 4.3 core (3.3 fallback)
#   make          release build (-O2)       make debug       -O0 -g + address/undefined sanitizers
#   make test     every test, both builds   make bench       ms per system against the 4 ms budget
#   make atlas    bake the glyph atlases    make stills      PPMs per view and HUD mode, headless
#   make run      play on the RTX 2050      make run-igpu    the same on the Radeon iGPU
#   make bench-igpu  the bench on the Radeon
#
#   make test ONLY=world.jump    only the tests whose "module.test_name" contains the text
#   make debug-test              the suite under the sanitizers only (release-test: -O2 only)
#   make soak                    the whole suite with much longer random play, before a release
#   make golden                  re-record the golden hashes; review `git diff tests/golden` after
#   make bench ONLY=view         only the bench lines whose name contains the text
CC      = gcc
WARN    = -Wall -Wextra -Werror -Wshadow -Wdouble-promotion -Wfloat-conversion
# -ffp-contract=off: a multiplication and an addition made one would round otherwise, and give
# another island for the same seed
CFLAGS  = -std=c99 -ffp-contract=off $(WARN) -D_POSIX_C_SOURCE=200809L -Isrc -Itests $(shell pkg-config --cflags sdl2)
LDLIBS  = $(shell pkg-config --libs sdl2) -lm
# -O2 alone vectorises only loops whose trip count is a constant; the cost model lets it vectorise the
# plain row loops of every per-cell system as well (float read-modify-write 0.36 -> 0.10 ns per cell).
# Without -fno-trapping-math a loop that chooses between two floats is not vectorised (the sway of
# the grass 0.55 -> 0.12 ms); it changes no result, only that nobody can ask for a signal when a
# float operation is invalid. Without -fno-math-errno a loop with a square root in it is not either
# (the wind on the grass 0.42 -> 0.11 ms); it only takes errno away from the maths functions.
# The alignment keeps a loop's speed from depending on where the linker happens to put it: over four
# placements "view clear + resolve (fine grid full)" took 132 to 195 us without it, 131 to 135 with it
RELEASE = -O2 -fvect-cost-model=dynamic -fno-trapping-math -fno-math-errno -falign-functions=64 -falign-loops=32
# no-sanitize-recover: an undefined-behaviour report ends the process with an error, like an
# address report does; by default it only prints and the run goes on to "test ok"
DEBUG   = -O0 -g -fsanitize=address,undefined -fno-sanitize-recover=all
ATLAS   = $(patsubst %,assets/atlas_%.raw,2x4 3x6 4x8 6x12 12x24 24x48)
NVIDIA  = __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia
# tests and stills never make the speakers sound
RUN     = env SDL_AUDIODRIVER=dummy nice -n 19
LSAN    = LSAN_OPTIONS=suppressions=tests/lsan.supp:print_suppressions=0

# Every list is a wildcard, so a new module, test file or bench file is found by its name
# and adding one never edits this file:
#   src/<module>.c          the game
#   tests/test_<module>.c   tests that need neither SDL nor GL
#   tests/gl_<module>.c     tests that need SDL or open the hidden GL window
#   tests/bench_<module>.c  bench lines
ENGINE   = $(filter-out src/main.c, $(wildcard src/*.c))
HEADLESS = $(filter-out src/app.c src/platform.c src/glr%.c, $(ENGINE))
TESTS    = $(wildcard tests/test_*.c)
GL_TESTS = $(wildcard tests/gl_*.c)
BENCHES  = $(wildcard tests/bench_*.c)

# A .c file under tests/ that none of the lists picks up would never run. Stop instead.
STRAY = $(filter-out tests/check.c tests/bench.c $(TESTS) $(GL_TESTS) $(BENCHES) \
          tests/harness_fails.c, $(shell find tests -name "*.c"))
ifneq ($(STRAY),)
$(error $(STRAY): not built. A test file is tests/test_<module>.c or tests/gl_<module>.c, a \
        bench file tests/bench_<module>.c, directly in tests/)
endif
# A scene without its row in scene_list.c could never be started: a merge may drop one. Stop.
SCENES   = $(patsubst scene_%,%,$(shell sed -n 's/^const SceneDef \(scene_[a-z0-9_]*\).*/\1/p' src/*.c))
LISTED   = $(shell sed -n 's/^ *SCENE(\([a-z0-9_]*\)).*/\1/p' src/scene_list.c)
UNLISTED = $(filter-out $(LISTED),$(SCENES))
ifneq ($(UNLISTED),)
$(error scene $(UNLISTED): no row in src/scene_list.c)
endif
ifneq ($(filter -%,$(ONLY)),)
$(error ONLY=$(ONLY): ONLY is a part of a test or bench name, not an option)
endif

# What every object is built from besides its own source: the flags and the list of files. The
# stamp is rewritten only when that text changes, and then everything is rebuilt. Without it a
# new flag reaches no old object, and a deleted test stays in the old binary and keeps passing.
CONFIG = $(CC) $(CFLAGS) : $(RELEASE) : $(DEBUG) : $(LDLIBS) : $(sort $(wildcard src/*.c tests/*.c))
STAMP  = build/config.stamp

objects = $(patsubst %.c,build/$(1)/%.o,$(2))

game: $(call objects,release,src/main.c $(ENGINE)) | $(ATLAS)
	$(CC) $(RELEASE) -o $@ $^ $(LDLIBS)

game-debug: $(call objects,debug,src/main.c $(ENGINE)) | $(ATLAS)
	$(CC) $(DEBUG) -o $@ $^ $(LDLIBS)

debug: game-debug

build/release/test: $(call objects,release,tests/check.c $(TESTS) $(GL_TESTS) $(ENGINE)) | $(ATLAS)
	$(CC) $(RELEASE) -o $@ $^ $(LDLIBS)

build/debug/test: $(call objects,debug,tests/check.c $(TESTS) $(GL_TESTS) $(ENGINE)) | $(ATLAS)
	$(CC) $(DEBUG) -o $@ $^ $(LDLIBS)

# Linking this is the check: the headless tests and the modules they cover must build
# without app.c, platform.c, glr*.c and SDL.
build/release/test-headless: $(call objects,release,tests/check.c $(TESTS) $(HEADLESS))
	$(CC) $(RELEASE) -o $@ $^ -lm

build/release/harness-fails: $(call objects,release,tests/check.c tests/harness_fails.c)
	$(CC) $(RELEASE) -o $@ $^ -lm

build/debug/harness-fails: $(call objects,debug,tests/check.c tests/harness_fails.c)
	$(CC) $(DEBUG) -o $@ $^ -lm

build/release/bench: $(call objects,release,tests/bench.c $(BENCHES) $(ENGINE))
	$(CC) $(RELEASE) -o $@ $^ $(LDLIBS)

build/release/%.o: %.c Makefile $(STAMP)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(RELEASE) -MMD -MP -c -o $@ $<

# The game itself at -O1: the sanitized suite takes a quarter of the time it takes at -O0. The frame
# pointers are for the stacks in the reports. To step through it in a debugger, all of it at -O0:
#   make debug DEBUG="-O0 -g -fsanitize=address,undefined"
build/debug/src/%.o: DEBUG += -O1 -fno-omit-frame-pointer

build/debug/%.o: %.c Makefile $(STAMP)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(DEBUG) -MMD -MP -c -o $@ $<

$(STAMP): FORCE
	@mkdir -p $(@D)
	@echo '$(CONFIG)' | cmp -s - $@ || echo '$(CONFIG)' > $@

FORCE:

-include $(wildcard build/*/*/*.d)

$(ATLAS) &: tools/bake_atlas.py
	python3 tools/bake_atlas.py

atlas:
	python3 tools/bake_atlas.py

# The sanitizer suite runs first, so a crashing test is reported with its stack. `game` is
# here because some warnings only fire at -O2, and it is the binary that gets played; the bench is
# only built, so that no change leaves it broken. The run is made where there is no settings.cfg,
# so your own settings cannot change the result.
test: length-check debug-test release-test harness-check build/release/test-headless \
      build/release/bench game game-debug
	@mkdir -p build/default-settings
	@ln -sfn ../../assets build/default-settings/assets
	cd build/default-settings && $(RUN) ../../game-debug --scene flat --headless --frames 120
	$(RUN) sh tools/replay_check.sh ./game-debug
	$(RUN) sh tools/window_check.sh ./game
	@echo "test ok$(if $(ONLY), (ONLY=$(ONLY): a part of the suite))"

debug-test: build/debug/test
	$(LSAN) $(RUN) build/debug/test $(ONLY)

release-test: build/release/test
	$(RUN) build/release/test $(ONLY)

# Random play finds rare moments by its length (test_share in tests/check.h): here all of it under
# the sanitizers, ten times what `make test` plays, and SOAK times all of it at -O2.
SOAK = 20
soak: build/debug/test build/release/test
	$(LSAN) $(RUN) build/debug/test --play 1 $(ONLY)
	$(RUN) build/release/test --play $(SOAK) $(ONLY)
	@echo "soak ok"

golden: build/release/test
	build/release/test --update-golden $(ONLY)

# The runner itself: a suite with failing checks must print them as recorded and exit 1, and
# none of these may pass: a filter that matches nothing, no play at all, a test that calls exit(0),
# undefined behaviour in the sanitizer build.
harness-check: build/release/harness-fails build/debug/harness-fails
	@build/release/harness-fails | sed 's/ *[0-9.]* ms//' > build/harness-fails.out
	@diff -u tests/harness_fails.expected build/harness-fails.out
	@build/release/harness-fails > /dev/null; test $$? -eq 1
	@build/release/harness-fails no_such_test > /dev/null; test $$? -eq 2
	@build/release/harness-fails --play 0 > /dev/null 2>&1; test $$? -eq 2
	@MISBEHAVE=1 build/release/harness-fails exits_with > /dev/null; test $$? -eq 1
	@MISBEHAVE=1 build/debug/harness-fails overflows_an > /dev/null 2>&1; test $$? -eq 1
	@echo "harness-check ok"

# 500 lines are the most for a file; a few old ones are longer and may only shrink.
length-check:
	@sh tools/length_check.sh

bench: build/release/bench | $(ATLAS)
	$(NVIDIA) $(RUN) build/release/bench $(ONLY)

bench-igpu: build/release/bench | $(ATLAS)
	$(RUN) build/release/bench $(ONLY)

STILL   = $(NVIDIA) $(RUN) ./game --headless --frames 400

stills: game
	@mkdir -p build
	$(STILL) --view topdown --dump 300:build/still-topdown.ppm
	$(STILL) --view side --dump 300:build/still-side.ppm
	$(STILL) --hud compact --dump 300:build/still-hud-compact.ppm
	$(STILL) --hud full --dump 300:build/still-hud-full.ppm

run: game
	$(NVIDIA) ./game

run-igpu: game
	__NV_PRIME_RENDER_OFFLOAD=0 ./game

clean:
	rm -rf game game-debug build

.PHONY: debug atlas test debug-test release-test soak golden harness-check length-check bench \
        bench-igpu stills run run-igpu clean FORCE
