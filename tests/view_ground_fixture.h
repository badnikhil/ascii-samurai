/* view_ground_fixture: what the tests of view_ground share: test_view_ground.c,
 * test_view_ground_side.c. */
#ifndef VIEW_GROUND_FIXTURE_H
#define VIEW_GROUND_FIXTURE_H
#include <math.h>
#include <stddef.h>

#include "sim.h"
#include "view.h"

#define SCREEN_COLS 320
#define SCREEN_ROWS 90
#define ZOOM_STEPS 3

static const float ZOOM_CPM[ZOOM_STEPS] = { 8, 16, 32 };

static inline void draw_side(const Sim *sim, Vec3 look_at, float cpm, ViewOut *out);

static inline void draw_side(const Sim *sim, Vec3 look_at, float cpm, ViewOut *out) {
    Camera camera = { look_at, look_at, cpm };
    ViewScene scene = { sim, &camera, 1.0f, look_at, 0 };
    view_draw(VIEW_SIDE, &scene, out);
}
#endif
