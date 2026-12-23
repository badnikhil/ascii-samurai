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
| F1 | debug HUD (fps, CPU step / draw / submit ms, GPU ms, GL renderer, marker) and the ground grid layer |
| F11 | toggle fullscreen |
| Esc | quit |

## The ground grid layer (with the debug HUD)

Everything that lives on the ground will be stored on one 0.25 m grid in 4 m tiles. Only the 64 m x 48 m
around the marker is stepped; a tile outside it sleeps and is brought up to date in one go when it wakes.
`./game --windowed --debug` shows this: the dotted lattice is the awake tiles, the marker leaves an amber
trail that fades over about 20 s, and a tile that has just woken shows for a few seconds how long it
slept. The trail has no seam where a slept tile meets one that stayed awake. The fourth HUD line gives the
awake rectangle in metres (it moves in 4 m jumps) and the number of tiles woken so far.

## Test, bench, stills

    make test       # per-module checks, both views' determinism hash, a GL picture check;
                    # runs under the release build AND the address/undefined sanitizer build
    make bench      # CPU ms per system (mean + worst) and GPU ms per frame against the 4 ms budget
    make stills     # headless: build/still-topdown.ppm and build/still-side.ppm at step 300
    ./game --headless --frames 600 --view side --dump 300:build/x.ppm   # any still from the scripted run

Headless simulation needs no display; the GL picture check and the stills open a hidden window.
