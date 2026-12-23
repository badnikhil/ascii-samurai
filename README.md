# ascii-samurai

An open-world ASCII sandbox written in C. A samurai walks a living world made of text: wind, grass, rain,
water and fire are simulated on a grid and drawn as glyphs. No objectives.

## Engine core (this branch)

Every frame is a grid of cells (one glyph index and one colour each) computed from a simulation that lives
in SI world space (x east, y north, z up, metres, 60 Hz fixed step, seeded). Two projections draw the same
state: an oblique top-down view and a side view, switched at runtime. One OpenGL 4.3 core pass stamps the
glyphs from pre-baked 1-bit DejaVu Sans Mono Bold atlases; the CPU never writes pixels in the window path.

The simulation has one root (`src/sim.c`): it owns the state of every system (clock, terrain, bodies) and
steps them in one fixed order. Physics always integrates real seconds; the calendar runs 60 times faster
(one game day in 24 real minutes) from 06:00 on the summer solstice through all four seasons. The sim knows
no view, so its state hash is the same in both views and at every zoom.

## Build and run

Needs gcc, SDL2 dev (`pkg-config sdl2`), Python 3 with Pillow (bakes the atlases once), OpenGL 4.3 (3.3
works with a warning). Run everything from the repo root.

    make            # release build -> ./game (bakes assets/atlas_*.raw on first run)
    make run        # play, fullscreen 1920x1080 per settings.cfg, on the RTX 2050 (PRIME offload);
                    # if the NVIDIA context cannot be made it falls back to the Radeon with a warning
    make run-igpu   # the same on the Radeon iGPU
    ./game --windowed --hud full       # a window with the full debug HUD
    ./game --view side                 # start in the side view
    ./game --scene core --debug        # a named scene with the debug HUD and the debug keys on;
                                       # an unknown name prints the list of scenes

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

A tap acts once and a held key does not repeat, at any display rate.

### Debug keys

They work only when the game was started with `--debug`; otherwise they are not bound at all. The F1 panel
shows the scene, the date, the clock and how high the sun and the moon stand, and lists the keys.

| Key | Action | `settings.cfg` name |
|---|---|---|
| P | pause, go on | `debug_pause` |
| . | while paused: one step (1/60 s) | `debug_step` |
| , | slow motion, a tenth of the speed, on / off | `debug_slow` |
| [ ] | an hour back / forward | `debug_hour_back` `debug_hour_forward` |
| - = | a day back / forward | `debug_day_back` `debug_day_forward` |
| T | time scale of the calendar: 60 (default) -> 600 -> 1 -> 60 | `debug_time_scale` |
| F5 to F8 | go to the scene's four places | `debug_place_1` to `debug_place_4` |
| 1 to 4 | the scene's own keys, if it has any | `debug_scene_1` to `debug_scene_4` |

The hour, day, time scale, place and scene keys also work while paused: each press then runs one step. They
are part of a recording (`--record`), so a played run makes the same jumps, also without `--debug`.

### Adding a scene

1. `src/scene_<name>.c` defines `const SceneDef scene_<name>` (see `src/scene_core.c`; the fields are explained
   in `src/scene_list.h`).
2. One row, `SCENE(<name>) \`, in `src/scene_list.c`, directly under the slot of the system it shows.

The Makefile finds the file, and `make test` runs every scene in the list.

To rebind, add `key_<name>=<key>[,<key>...]` lines to `settings.cfg`, for example `key_jump=j,pad_a`.
The listed keys replace the action's keys, a key taken from another action leaves that action without
it, and `none` leaves an action without keys. A key line that cannot be read prints a warning with its
line number and that action keeps its default keys; the game still starts. Keys are named for their
place on a US keyboard: `a`..`z`, `0`..`9`, `f1`..`f12`, `space tab escape enter backspace lshift rshift
lctrl rctrl lalt ralt up down left right comma period slash semicolon quote lbracket rbracket minus
equals backslash grave`, and on a gamepad `pad_a pad_b pad_x pad_y pad_back pad_start pad_lstick
pad_rstick pad_lshoulder pad_rshoulder pad_up pad_down pad_left pad_right pad_ltrigger pad_rtrigger`.
`pad_deadzone=0.24` is the part of the stick's travel that reads as centred (0 to 0.9).

## Test, bench, stills

    make test       # every test under the sanitizer build, then the release build; then the runner's
                    # own check, the headless link check, a sanitized headless run, a run that is
                    # recorded and played back to the same grid hash, and the window loop for two
                    # seconds on an offscreen driver (nothing appears on screen); ends "test ok"
    make test ONLY=world.jump   # only the tests whose "module.test_name" contains the text
    make debug-test             # the sanitizer suite alone (release-test: the -O2 suite alone)
    make golden     # re-record the golden hashes after an intended change of output
    make bench      # ms per system (mean, worst, budget) and the frame total against 4 ms, on the
                    # RTX 2050; the header names the renderer
    make bench-igpu # the same on the Radeon iGPU
    make stills     # headless stills at step 300: both views, and the HUD compact / full
                    # (build/still-topdown.ppm, still-side.ppm, still-hud-compact.ppm, still-hud-full.ppm)
    ./game --headless --frames 600 --view side --dump 300:build/x.ppm   # any still from the scripted run
    ./game --headless --frames 600     # ends with the sim line: seed, step, calendar, sim hash
                                       # (identical with --view topdown and --view side)
    ./game --record build/run.script              # play; every step's input is saved on exit
    ./game --headless --frames 600 --play build/run.script   # the same run again, step for step

Headless simulation needs no display; the GL picture tests, the GL bench lines and the stills open a
hidden window and are skipped (and say so) without one.

An input script is a text file with one line per 60 Hz step: the move and aim vectors, the throw charge,
then the actions by name (`run` = held, `+jump` = pressed this step, `-throw` = released this step). The
same seed, scene, settings and script give the same run: `--play` under `--headless` prints the same grid hash
as a headless recording made with the same settings, view and `--frames`. Recording holds half an hour
of play; past the end of a script the played input is neutral.

### Adding tests and bench lines

One new file per module, found by its name; there is no list to edit, and a name that matches no pattern
stops the build.

- `tests/test_<module>.c`: tests. The guide with an example is at the top of `tests/check.h`.
- `tests/gl_<module>.c`: tests that need SDL or the hidden GL window.
- `tests/bench_<module>.c`: bench lines. The guide is at the top of `tests/bench.h`.
- `tests/golden/<test file>.txt`: recorded hashes. When the output is meant to change, run `make golden`, look
  at `git diff tests/golden`, and say why in the commit message.

## Sun and moon

`src/sun.c` gives the sun's direction, altitude, sunrise, sunset and day length for a day of the year (1 to
365), a time of day and a latitude. `src/moon.c` gives the moon's direction, phase, lit part, light on the
ground in lux, and its next rise, highest point and set. The moon is placed from the sun's position, so the
two agree. `src/celestial.h` holds the sky geometry they share. The site is 35.0 N (Kyoto), the clock is
local solar time (the sun is due south at 12:00:00), and the moon is new at 00:00 on day 172 of year 1.

    ./game --almanac 172   # prints that day's sun and moon and exits. 21 June, new moon: sunrise 04:44:38,
                           # sun 78.4 deg up at noon, a 2 m post casts 0.41 m, day length 14:30:43
    ./game --almanac 186   # full moon: it rises at 19:15 as the sun sets at 19:12
    ./game --almanac 355   # 21 December: sun 31.6 deg up at noon, shadow 3.26 m, day length 09:47:54
