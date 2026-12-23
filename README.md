# ascii-samurai

An open-world ASCII sandbox written in C. A samurai walks a living world made of text: wind, grass, rain,
water and fire are simulated on a grid and drawn as glyphs. No objectives.

## Engine core (this branch)

Every frame is a grid of cells (one glyph index and one colour each) computed from a simulation that lives
in SI world space (x east, y north, z up, metres, 60 Hz fixed step, seeded). Two projections draw the same
state: an oblique top-down view and a side view, switched at runtime. One OpenGL 4.3 core pass stamps the
glyphs from pre-baked 1-bit DejaVu Sans Mono Bold atlases; the CPU never writes pixels in the window path.

## Build and run

Needs gcc, SDL2 dev (`pkg-config sdl2`), Python 3 with Pillow (bakes the atlases once), OpenGL 4.3 (3.3
works with a warning). Run everything from the repo root.

    make            # release build -> ./game (bakes assets/atlas_*.raw on first run)
    make run        # play, fullscreen 1920x1080 per settings.cfg, on the RTX 2050 (PRIME offload);
                    # if the NVIDIA context cannot be made it falls back to the Radeon with a warning
    make run-igpu   # the same on the Radeon iGPU
    ./game --windowed --hud full       # a window with the full debug HUD (--debug is the same)
    ./game --view side                 # start in the side view

`settings.cfg` (key=value) holds the framebuffer size, cell size, cells per metre, fullscreen, the start
view, the seed and the feature toggles (`combat=0`). Command-line flags override it for one run.

## Keys

| Key | Action |
|---|---|
| W A S D / arrows | walk (W = north) |
| Shift | run |
| J / Space | jump (primary action) |
| K | secondary action (unused yet) |
| V | switch view: top-down / side |
| Z | zoom, cycling 16 (default, 20 m across) -> 8 (wide, 40 m) -> 32 (close) -> 16 cells per metre |
| F1 | debug HUD, cycles off / compact (fps + frame ms, top right) / full panel (frame, CPU, GPU, view, world, key legend) |
| F11 | toggle fullscreen |
| Esc | quit |

## Test, bench, stills

    make test       # every test under the sanitizer build, then the release build; then the runner's
                    # own check, the headless link check and a sanitized headless run; ends "test ok"
    make test ONLY=world.jump   # only the tests whose "module.test_name" contains the text
    make debug-test             # the sanitizer suite alone (release-test: the -O2 suite alone)
    make golden     # re-record the golden hashes after an intended change of output
    make bench      # ms per system (mean, worst, budget) and the frame total against 4 ms, on the
                    # RTX 2050; the header names the renderer
    make bench-igpu # the same on the Radeon iGPU
    make stills     # headless stills at step 300: both views, and the HUD compact / full
                    # (build/still-topdown.ppm, still-side.ppm, still-hud-compact.ppm, still-hud-full.ppm)
    ./game --headless --frames 600 --view side --dump 300:build/x.ppm   # any still from the scripted run

Headless simulation needs no display; the GL picture tests, the GL bench lines and the stills open a
hidden window and are skipped (and say so) without one.

### Adding tests and bench lines

One new file per module, found by its name; there is no list to edit, and a name that matches no pattern
stops the build.

- `tests/test_<module>.c`: tests. The guide with an example is at the top of `tests/check.h`.
- `tests/gl_<module>.c`: tests that need the hidden GL window.
- `tests/bench_<module>.c`: bench lines. The guide is at the top of `tests/bench.h`.
- `tests/golden/<test file>.txt`: recorded hashes. When the output is meant to change, run `make golden`, look
  at `git diff tests/golden`, and say why in the commit message.

## Sun and moon

`src/sun.c` gives the sun's direction, altitude, declination, sunrise, sunset and day length for a day of
the year (1 to 365), a time of day and a latitude. `src/moon.c` gives the moon's direction, phase, lit
fraction, the way its lit edge faces, its light on the ground in lux, and its next rise, culmination and
set; the moon is placed from the sun's position, so the two always agree. `src/celestial.h` holds the sky
geometry they share. The site is 35.0 N (Kyoto). The clock is local solar time: the sun is
due south at 12:00:00. The moon is new at 00:00 on day 172 of year 1. Nothing draws the sky yet; until a
scene has a clock, check it as a table:

    ./game --almanac 172   # 21 June, new moon: sunrise 04:44:38 at 60.3 deg, noon altitude 78.4 deg,
                           # a 2 m post casts 0.41 m toward north, day length 14:30:43;
                           # the moon rises at 04:59 and sets at 19:57, with the sun
    ./game --almanac 179   # first quarter: half lit, highest at 18:20, an hour before sunset
    ./game --almanac 186   # full moon: rises at 19:15 as the sun sets at 19:13
    ./game --almanac 355   # 21 December: noon altitude 31.6 deg, shadow 3.26 m, day length 09:47:54
