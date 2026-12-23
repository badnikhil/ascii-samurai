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
int32_t test_view_frame_run(void);        /* project / unproject: tests/test_view_frame.c */
int32_t test_view_occlusion_run(void);    /* resolve, slab rule: tests/test_view_occlusion.c */
int32_t test_view_run(const Settings *s); /* both views + scene determinism: tests/test_view.c */
int32_t test_glyphs_run(void);            /* the shared glyph vocabulary: tests/test_glyphs.c */
int32_t test_gl_run(void);    /* atlas file layout + the glyph pass picture: tests/test_gl.c */
int32_t test_input_run(void); /* frame steps, latched keys: tests/test_input.c */
int32_t test_hud_run(void);   /* layout helpers, stats, panels: tests/test_hud.c */
#endif
