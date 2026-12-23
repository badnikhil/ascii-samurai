/* selftest: `make test` runs every module's checks (./game --headless --test);
 * `make bench` prints CPU ms per system and GPU ms per frame against the frame
 * budget (./game --headless --bench). */
#ifndef SELFTEST_H
#define SELFTEST_H
#include <stdint.h>

#include "settings.h"

int selftest_run(const Settings *s); /* process exit code */
int bench_run(const Settings *s);

int32_t test_core_run(void);              /* rng, settings, grid: tests/test_core.c */
int32_t test_world_run(void);             /* tests/test_world.c */
int32_t test_view_run(const Settings *s); /* both views + scene determinism: tests/test_view.c */
int32_t test_input_run(void);             /* keys, actions, edges per step: tests/test_input.c */
int32_t test_input_script_run(void); /* the step-per-line file, replay: tests/test_input_script.c */
int32_t test_platform_run(void);     /* SDL events and gamepad to input: tests/test_platform.c */
int32_t test_gl_run(void);       /* atlas file layout + the glyph pass picture: tests/test_gl.c */
int32_t test_timestep_run(void); /* the fixed-step accumulator: tests/test_timestep.c */
int32_t test_hud_run(void);      /* layout helpers, stats, panels: tests/test_hud.c */
#endif
