#include "selftest.h"

#include <math.h>
#include <stdlib.h>

#include "check.h"
#include "scene.h"
#include "view.h"

#define TEST_STEPS 300
#define CENTRE_TOLERANCE_CELLS 2

static int32_t test_view_centres_marker(void);
static int32_t test_scene_is_deterministic(const Settings *st);
static int32_t test_zoom_cycles_default_wide_close(void);
static int32_t test_k_throws_a_stone_that_lands_and_rests(void);
static uint32_t scene_hash_after(const Settings *st, ViewKind view, int32_t steps);

int32_t test_view_run(const Settings *st) {
    return test_view_centres_marker() + test_scene_is_deterministic(st) +
           test_zoom_cycles_default_wide_close() + test_k_throws_a_stone_that_lands_and_rests();
}

static int32_t test_view_centres_marker(void) {
    int32_t failures = 0;
    World w;
    world_init(&w, 1);
    world_add_entity(&w, (Vec3){ 20, 20, 0 }, 0.3f, 1.7f);
    Camera c = { { 20, 20 }, { 20, 20 }, 8 };
    ViewScene scene = { &w, &c, 1.0f };
    ViewOut out;
    if (!view_out_init(&out, 40, 20)) {
        CHECK(false, "view_out_init");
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
    CHECK(scene_init(&s, 1, VIEW_TOPDOWN, 16), "scene_init");
    Input in = { 0 };
    in.pressed[ACT_ZOOM] = true;
    scene_apply_input(&s, &in);
    CHECK(fabsf(s.camera.cells_per_metre - 8) < 1e-3f, "first Z zooms out to 8 cells/m");
    scene_apply_input(&s, &in);
    CHECK(fabsf(s.camera.cells_per_metre - 32) < 1e-3f, "second Z zooms in to 32");
    scene_apply_input(&s, &in);
    CHECK(fabsf(s.camera.cells_per_metre - 16) < 1e-3f, "third Z is back at the default");
    scene_shutdown(&s);
    return failures;
}

/* thrown west, away from the hill (east of the marker a stone rolls back down to it) */
static int32_t test_k_throws_a_stone_that_lands_and_rests(void) {
    int32_t failures = 0;
    Scene s;
    if (!scene_init(&s, 1, VIEW_TOPDOWN, 16)) {
        return 1;
    }
    s.facing = (Vec2){ -1, 0 };
    Input in = { 0 };
    in.pressed[ACT_SECONDARY] = true;
    for (int32_t i = 0; i < 2 * STONES_MAX; i++) { /* twice the limit: the oldest make room */
        scene_apply_input(&s, &in);
        scene_step(&s);
    }
    CHECK(s.world.nents == 1 + STONES_MAX, "K throws stones, and only so many lie around");
    for (int32_t i = 0; i < 20 * SIM_HZ; i++) {
        scene_step(&s);
    }
    const Entity *stone = &s.world.ents[s.stones.entity_of[0]];
    float ground = terrain_height(&s.world.terrain, stone->pos.x, stone->pos.y);
    CHECK(s.stones.bodies.awake_count == 0, "all of them come to rest");
    CHECK(stone->pos.x < s.world.ents[s.marker].pos.x - 5, "in the direction they were thrown");
    CHECK(fabsf(stone->pos.z - ground) < 1e-2f, "and lie on the ground where they are drawn");
    scene_shutdown(&s);
    return failures;
}

static uint32_t scene_hash_after(const Settings *st, ViewKind view, int32_t steps) {
    Scene s;
    ViewOut out;
    if (!scene_init(&s, st->seed, view, st->cells_per_metre) ||
        !view_out_init(&out, st->fb_w / st->cell_w, st->fb_h / st->cell_h)) {
        return 0;
    }
    Input in = { 0 };
    for (int32_t i = 0; i < steps; i++) {
        scene_script(&in, s.world.step);
        scene_apply_input(&s, &in);
        scene_step(&s);
    }
    scene_draw(&s, 0.5f, &out);
    const Vec3 p = s.world.ents[s.marker].pos;
    bool nan = isnan(p.x) || isnan(p.y) || isnan(p.z);
    uint32_t h = nan ? 0 : grid_hash(&out.world) ^ (grid_hash(&out.fine) * 31u);
    view_out_free(&out);
    scene_shutdown(&s);
    return h;
}
