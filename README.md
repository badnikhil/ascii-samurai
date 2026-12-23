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
view, the seed, the feature toggles (`combat=0`) and the key bindings. Command-line flags override it for
one run.

## Keys

Movement is in world directions in both views: W is always north. In the side view that is into the
screen, and S is towards you.

| Key | Gamepad | Action | `settings.cfg` name |
|---|---|---|---|
| W A S D / arrows | left stick, d-pad | walk north / west / south / east | `move_north` `move_west` `move_south` `move_east` |
| Shift | right trigger | run | `run` |
| Space | A | jump | `jump` |
| J | X | attack (no use yet) | `attack` |
| K | Y | sheathe (no use yet) | `sheathe` |
| E | B | interact (no use yet) | `interact` |
| F | right shoulder | throw, hold to charge (no use yet) | `throw` |
| C | left shoulder | crouch while held (no use yet) | `crouch` |
| X | left stick click | sit (no use yet) | `sit` |
| Tab | Start | menu (no use yet) | `menu` |
| V | Back | switch view: top-down / side | `view` |
| Z | right stick click | zoom, cycling 16 (default, 20 m across) -> 8 (wide, 40 m) -> 32 (close) -> 16 cells per metre | `zoom` |
| F1 | | debug HUD, cycles off / compact (fps + frame ms, top right) / full panel (frame, CPU, GPU, view, world, key legend) | `debug_hud` |
| F11 | | toggle fullscreen | `fullscreen` |
| Esc | | quit | `quit` |

A tap acts once and a held key does not repeat, at any display rate. The debug keys reserved for later
(`debug_pause` P, `debug_step` period, `debug_hour_back` / `debug_hour_forward` the square brackets,
`debug_time_scale` T, `debug_teleport_1`..`4` F5..F8, `debug_layer_1`..`9` the digits) do nothing yet.

To rebind, add `key_<name>=<key>[,<key>...]` lines to `settings.cfg`, for example `key_jump=j,pad_a`. The
listed keys replace the action's keys, a key taken from another action leaves that action without it,
and `none` leaves an action without keys. A key line that cannot be read prints a warning with
its line number and that action keeps its default keys; the game still starts. Keys are named for their place on a US keyboard: `a`..`z`,
`0`..`9`, `f1`..`f12`, `space tab escape enter backspace lshift rshift lctrl rctrl lalt ralt up down left
right comma period slash semicolon quote lbracket rbracket minus equals backslash grave`, and on a
gamepad `pad_a pad_b pad_x pad_y pad_back pad_start pad_lstick pad_rstick pad_lshoulder pad_rshoulder
pad_up pad_down pad_left pad_right pad_ltrigger pad_rtrigger`. `pad_deadzone=0.24` is the part of the
stick's travel that reads as centred (0 to 0.9).

## Test, bench, stills

    make test       # per-module checks, both views' determinism hash, a GL picture check;
                    # runs under the release build AND the address/undefined sanitizer build
    make bench      # CPU ms per system (mean + worst) and GPU ms per frame against the 4 ms budget
    make bench-igpu # the same on the Radeon iGPU (make bench uses the RTX 2050)
    make stills     # headless stills at step 300: both views, and the HUD compact / full
                    # (build/still-topdown.ppm, still-side.ppm, still-hud-compact.ppm, still-hud-full.ppm)
    ./game --headless --frames 600 --view side --dump 300:build/x.ppm   # any still from the scripted run
    ./game --record build/run.script              # play; every step's input is saved on exit
    ./game --headless --frames 600 --play build/run.script   # the same run again, step for step

Headless simulation needs no display; the GL picture check and the stills open a hidden window.

An input script is a text file with one line per 60 Hz step: the move and aim vectors, the throw charge,
then the actions by name (`run` = held, `+jump` = pressed this step, `-throw` = released this step). The
same seed and the same script give the same run, so `--play` under `--headless` prints the same grid hash
as the session that was recorded. Recording holds half an hour of play; past the end of a script the
played input is neutral.
