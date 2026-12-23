/* selftest: `make test` runs every module's checks (./game --headless --test);
 * `make bench` prints CPU ms per system and GPU ms per frame against the frame
 * budget (./game --headless --bench). */
#ifndef SELFTEST_H
#define SELFTEST_H
#include <stdint.h>

#include "settings.h"

int selftest_run(const Settings *s); /* process exit code */
int bench_run(const Settings *s);

int32_t test_core_run(void);              /* rng, grid: tests/test_core.c */
int32_t test_settings_run(void);          /* the parser: tests/test_settings.c */
int32_t test_settings_file_run(void);     /* write, save, load, fuzz: tests/test_settings_file.c */
int32_t test_settings_menu_run(void);     /* rows as a menu sees them: tests/test_settings_menu.c */
int32_t test_menu_run(void);              /* the pause menu: tests/test_menu.c */
int32_t test_world_run(void);             /* tests/test_world.c */
int32_t test_view_run(const Settings *s); /* both views + scene determinism: tests/test_view.c */
int32_t test_gl_run(void);
int32_t test_input_run(void);
int32_t test_hud_run(void); /* layout helpers, stats, panels: tests/test_hud.c */
/* timestep accumulator + key-edge latch: tests/test_input.c */ /* atlas file layout + the glyph
                                                                   pass picture: tests/test_gl.c
                                                                 */
#endif
