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
| Esc | pause menu |

## Pause menu

Esc stops the world where it is and opens Resume / Settings / Quit. Up / Down or W / S moves, Enter or Space
selects, Esc goes back one level (from the menu itself: resume).

Settings lists the options with their values; Left / Right or A / D changes one. Zoom, fullscreen and view change
at once, a new world seed "needs restart". Leaving the screen writes the values changed there into `settings.cfg` as
it is at that moment. All other lines stay as they are, also ones you edited while the game was running, and
`--windowed`, `--view` and `--seed` stay one-run flags. If the file cannot be written, the menu says "Not saved".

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
    ./game --headless --frames 31 --menu settings --dump 30:build/menu.ppm   # the menu (or: --menu main)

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

## Settings file

`settings.cfg` is read at start-up, and the game starts whatever it holds. A line it cannot use prints one
warning with the file and the line, and that key takes its default:

    settings.cfg:5: cells_per_metre: "nan" is not a number from 1 to 64; using the default 16
    settings.cfg:9: unknown key "fulscreen"; line ignored

On/off keys take `1`/`0`, `true`/`false`, `yes`/`no` or `on`/`off`. Out-of-range numbers are rejected, not
clamped. A key set twice takes its last line (with a warning). A missing key, or no file at all, means the
defaults. `make atlas` bakes glyphs for 6x12 and 12x24 cells; any other cell size starts the game at 6x12.
