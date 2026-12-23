# ascii-samurai engine core. C99 + SDL2 (window, input, GL context) + OpenGL 4.3 core (3.3 fallback).
#   make          release build (-O2)       make debug       -O0 -g + address/undefined sanitizers
#   make test     self-checks, both builds  make bench       ms per system against the 4 ms budget
#   make atlas    bake the glyph atlases    make stills      one PPM per view from a headless run
#   make run      play (per settings.cfg)   make run-nvidia  the same on the RTX 2050 (PRIME offload)
CC      = gcc
WARN    = -Wall -Wextra -Werror -Wshadow -Wdouble-promotion
CFLAGS  = -std=c99 $(WARN) -D_POSIX_C_SOURCE=200809L -Isrc -Itests $(shell pkg-config --cflags sdl2)
LDLIBS  = $(shell pkg-config --libs sdl2) -lm
SRC     = $(wildcard src/*.c) $(wildcard tests/*.c)
HDR     = $(wildcard src/*.h) $(wildcard tests/*.h)
ATLAS   = assets/atlas_3x6.raw assets/atlas_6x12.raw assets/atlas_12x24.raw assets/atlas_24x48.raw
# -O2 alone vectorises only loops whose trip count is a constant; the cost model lets it vectorise the
# plain row loops of every per-cell system as well (float read-modify-write 0.6 -> 0.1 ns per cell)
OPT     = -O2 -fvect-cost-model=dynamic
NVIDIA  = __NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia

game: $(SRC) $(HDR) | $(ATLAS) build
	$(CC) $(CFLAGS) $(OPT) -o $@ $(SRC) $(LDLIBS)

game-debug: $(SRC) $(HDR) | $(ATLAS) build
	$(CC) $(CFLAGS) -O0 -g -fsanitize=address,undefined -o $@ $(SRC) $(LDLIBS)

debug: game-debug

$(ATLAS): tools/bake_atlas.py
	python3 tools/bake_atlas.py

atlas:
	python3 tools/bake_atlas.py

build:
	mkdir -p build

test: game game-debug
	nice -n 19 ./game --headless --test
	nice -n 19 ./game-debug --headless --test
	nice -n 19 ./game-debug --headless --frames 120

bench: game
	nice -n 19 ./game --headless --bench

stills: game
	nice -n 19 ./game --headless --frames 400 --view topdown --dump 300:build/still-topdown.ppm
	nice -n 19 ./game --headless --frames 400 --view side --dump 300:build/still-side.ppm

run: game
	./game

run-nvidia: game
	$(NVIDIA) ./game

clean:
	rm -rf game game-debug build

.PHONY: debug atlas test bench stills run run-nvidia clean
