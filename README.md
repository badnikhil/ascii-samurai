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
    make run        # play, fullscreen 1920x1080 per settings.cfg
    make run-nvidia # the same on the RTX 2050 (PRIME offload)
    ./game --windowed --debug          # a window with the frame-time HUD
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
| Z | zoom: 8 / 16 / 32 cells per metre |
| F1 | debug HUD: fps, CPU step / draw / submit ms, GPU ms, GL renderer, marker position |
| F11 | toggle fullscreen |
| Esc | quit |

## Test, bench, stills

    make test       # per-module checks, both views' determinism hash, a GL picture check;
                    # runs under the release build AND the address/undefined sanitizer build
    make bench      # CPU ms per system (mean + worst) and GPU ms per frame against the 4 ms budget
    make stills     # headless: build/still-topdown.ppm and build/still-side.ppm at step 300
    ./game --headless --frames 600 --view side --dump 300:build/x.ppm   # any still from the scripted run

Headless simulation needs no display; the GL picture check and the stills open a hidden window.

## Settings file

`settings.cfg` is read at start-up, and the game starts whatever it holds. A line it cannot use prints one
warning with the file and the line, and that key takes its default:

    settings.cfg:5: cells_per_metre: "nan" is not a number from 1 to 64; using the default 16
    settings.cfg:9: unknown key "fulscreen"; line ignored

On/off keys take `1`/`0`, `true`/`false`, `yes`/`no` or `on`/`off`. Out-of-range numbers are rejected, not
clamped. A key set twice takes its last line (with a warning). A missing key, or no file at all, means the
defaults.
