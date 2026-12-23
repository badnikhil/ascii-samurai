#include "selftest.h"

#include <math.h>
#include <stdlib.h>

#include "check.h"
#include "scene.h"
#include "view.h"

#define TEST_STEPS 300
#define CENTRE_TOLERANCE_CELLS 2
#define GROUND_POSTS 40 /* flat, and wider than the 5 m the test view shows around (20, 20) */

static int32_t test_view_centres_marker(void);
static int32_t test_scene_is_deterministic(const Settings *st);
static int32_t test_zoom_cycles_default_wide_close(void);
static uint32_t scene_hash_after(const Settings *st, ViewKind view, int32_t steps);

int32_t test_view_run(const Settings *st) {
    return test_view_centres_marker() + test_scene_is_deterministic(st) +
           test_zoom_cycles_default_wide_close();
}

static int32_t test_view_centres_marker(void) {
    int32_t failures = 0;
    Terrain flat;
    if (!terrain_init(&flat, GROUND_POSTS, GROUND_POSTS)) {
        CHECK(false, "terrain_init");
        return failures;
    }
    World w;
    world_init(&w, &flat, 1);
    world_add_entity(&w, (Vec3){ 20, 20, 0 }, 0.3f, 1.7f);
    Camera c = { { 20, 20 }, { 20, 20 }, 8 };
    ViewScene scene = { &w, &c, 1.0f };
    ViewOut out;
    if (!view_out_init(&out, 40, 20)) {
        CHECK(false, "view_out_init");
        terrain_shutdown(&flat);
        return failures;
    }
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        view_draw(view_of((ViewKind)v), &scene, &out);
        int32_t lit = 0, ground = 0;
        int64_t col_sum = 0;
        for (int32_t i = 0; i < out.fine.cols * out.fine.rows; i++) {
            if (out.fine.cells[i].glyph) {
                lit++;
                col_sum += i % out.fine.cols;
            }
        }
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            ground += out.world.cells[i].glyph != GLYPH_NONE;
        }
        CHECK(lit > 0 && ground > 0, "the view draws the marker and the ground");
        CHECK(lit > 0 && llabs(col_sum / lit - out.fine.cols / 2) <= CENTRE_TOLERANCE_CELLS,
              "marker centred");
        CHECK(out.scroll.x >= 0 && out.scroll.x < 1 && out.scroll.y >= 0 && out.scroll.y < 1,
              "scroll in [0,1)");
    }
    view_out_free(&out);
    terrain_shutdown(&flat);
    return failures;
}

static int32_t test_scene_is_deterministic(const Settings *st) {
    int32_t failures = 0;
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        ViewKind kind = (ViewKind)v;
        uint32_t a = scene_hash_after(st, kind, TEST_STEPS),
                 b = scene_hash_after(st, kind, TEST_STEPS);
        CHECK(a != 0 && a == b, "same seed + script gives the same grids, with no NaN");
        printf("  %s view: grid hash %08x after %d steps\n", view_of(kind)->name, a, TEST_STEPS);
    }
    return failures;
}

/* Z from the default: wide first (zoom out), then close, then back */
static int32_t test_zoom_cycles_default_wide_close(void) {
    int32_t failures = 0;
    Scene s;
    if (!scene_init(&s, &(SimConfig){ .seed = 1 }, VIEW_TOPDOWN, 16)) {
        CHECK(false, "scene_init");
        return failures;
    }
    Input in = { 0 };
    in.pressed[ACT_ZOOM] = true;
    scene_step(&s, &in);
    CHECK(fabsf(s.camera.cells_per_metre - 8) < 1e-3f, "first Z zooms out to 8 cells/m");
    scene_step(&s, &in);
    CHECK(fabsf(s.camera.cells_per_metre - 32) < 1e-3f, "second Z zooms in to 32");
    scene_step(&s, &in);
    CHECK(fabsf(s.camera.cells_per_metre - 16) < 1e-3f, "third Z is back at the default");
    scene_shutdown(&s);
    return failures;
}

static uint32_t scene_hash_after(const Settings *st, ViewKind view, int32_t steps) {
    Scene s;
    if (!scene_init(&s, &(SimConfig){ .seed = st->seed }, view, st->cells_per_metre)) {
        return 0;
    }
    ViewOut out;
    if (!view_out_init(&out, st->fb_w / st->cell_w, st->fb_h / st->cell_h)) {
        scene_shutdown(&s);
        return 0;
    }
    Input in = { 0 };
    for (int32_t i = 0; i < steps; i++) {
        scene_script(&in, sim_step_count(&s.sim));
        scene_step(&s, &in);
    }
    scene_draw(&s, 0.5f, &out);
    const Vec3 p = s.sim.world.ents[s.marker].pos;
    bool nan = isnan(p.x) || isnan(p.y) || isnan(p.z);
    uint32_t h = nan ? 0 : grid_hash(&out.world) ^ (grid_hash(&out.fine) * 31u);
    view_out_free(&out);
    scene_shutdown(&s);
    return h;
}
