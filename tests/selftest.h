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
int32_t test_moon_run(void);              /* tests/test_moon.c */
int32_t test_view_run(const Settings *s); /* both views + scene determinism: tests/test_view.c */
int32_t test_gl_run(void);      /* atlas file layout + the glyph pass picture: tests/test_gl.c */
int32_t test_input_run(void);   /* timestep accumulator + key-edge latch: tests/test_input.c */
int32_t test_hud_run(void);     /* layout helpers, stats, panels: tests/test_hud.c */
int32_t test_sun_run(void);     /* sun ephemeris, sky geometry: tests/test_sun.c */
int32_t test_almanac_run(void); /* the printed day of sun and moon: tests/test_almanac.c */
#endif
