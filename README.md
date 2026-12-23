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

### Adding tests

A module's tests are one file, `tests/test_<module>.c` (`tests/gl_<module>.c` when they need the hidden GL
window). `make test` finds the file by its name: no list to edit.

    #include "check.h"

    #include "world.h"

    TEST(one_second_at_3_mps_moves_3_m) {
        World world;
        world_init(&world, 1);
        ...
        CHECK_NEAR(marker->pos.x, 13.0f, 0.01f);
    }

- One concept per test, named for what is true. Build, operate, check.
- `CHECK(condition)`, `CHECK_INT(actual, expected)`, `CHECK_NEAR(actual, expected, tolerance)`,
  `CHECK_REL(actual, expected, relative)`. A failure prints
  `FAIL tests/test_world.c:41: test_name: pos.x: expected 13 +/- 0.01, actual 12.4`, the test goes on, and the
  run exits non-zero. `REQUIRE(condition)` fails the same way and leaves the test. NaN never passes.
- A test that owns storage uses a fixture (`FIXTURE(Type, setup, teardown)` + `TEST_F(Type, name)`): the
  teardown runs however the test ends.
- Scratch files only through `test_tmp_path("name")`: unique per run under `build/`, deleted by the harness.
- No wall clock, no `settings.cfg` (use `settings_defaults`), no dependence on another test or on the order.
- Determinism: `CHECK_GOLDEN("key", hash)` compares with the value recorded in
  `tests/golden/<test file>.txt`, the same value in both builds. When the output is meant to change, run
  `make golden`, look at `git diff tests/golden`, and say why in the commit message. A golden value is never
  edited to make a red test green without that look.

### Adding a bench line

One file per module, `tests/bench_<module>.c`, found by its name:

    #include "bench.h"

    BENCH(grass_step, "grass_step (meadow 64x48 m)", BENCH_SIM, 300) {
        ...build the fixed scene...
        while (bench_next_frame(bench)) {   /* 60 warm-up frames, then 600 measured */
            ...untimed set-up of the frame...
            bench_begin(bench);
            grass_step(&meadow.grass, &wind, SIM_DT_S);
            bench_end(bench);
        }
        ...free the scene...
    }

The group (`BENCH_SIM`, `BENCH_DRAW_TOPDOWN`, `BENCH_DRAW_SIDE`, `BENCH_SUBMIT`, `BENCH_GPU`,
`BENCH_OFF_FRAME`) says which frame total the line counts towards; the last argument is the line's budget in
microseconds. The table flags a line over its budget (`OVER`) and a worst case more than three times the mean
(`SPIKE`: something allocated, faulted or was preempted in the frame). `make bench` exits non-zero when the
default view's total (sim + draw + submit) is over 4 ms. Run it on an idle machine.
