#include "test_math.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>

#include "check.h"
#include "noise_scene.h"

#define SEED 7u
#define COLS 40
#define ROWS 20
#define CELLS_PER_METRE 8.0f

static int32_t test_noise_scene_pans_at_walk_and_run_speed(void);
static int32_t test_noise_scene_topdown_brightness_is_the_field(void);
static int32_t test_noise_scene_side_profile_is_the_field(void);
static int32_t test_noise_scene_draw_is_repeatable_and_seeded(void);
static int32_t test_noise_scene_caption_names_the_field(void);
static uint8_t level_of(float value);
static uint32_t drawn_hash(uint32_t seed, ViewKind view);

int32_t test_noise_scene_run(void) {
    return test_noise_scene_pans_at_walk_and_run_speed() +
           test_noise_scene_topdown_brightness_is_the_field() +
           test_noise_scene_side_profile_is_the_field() +
           test_noise_scene_draw_is_repeatable_and_seeded() +
           test_noise_scene_caption_names_the_field();
}

static int32_t test_noise_scene_pans_at_walk_and_run_speed(void) {
    int32_t failures = 0;
    NoiseScene n;
    noise_scene_init(&n, SEED);
    Input east = { .move = { 1, 0 } }, north_running = { .move = { 0, 1 }, .run = true };
    for (int32_t i = 0; i < SIM_HZ; i++) {
        noise_scene_step(&n, &east);
    }
    CHECK(fabsf(n.focus.x - 10) < 1e-3f && n.focus.y == 0, "one second of walking east is 10 m");
    for (int32_t i = 0; i < SIM_HZ; i++) {
        noise_scene_step(&n, &north_running);
    }
    CHECK(fabsf(n.focus.y - 50) < 1e-2f, "one second of running north is 50 m");
    CHECK(fabsf(n.walked_m - 60) < 1e-2f, "the walked distance adds up to 60 m");
    CHECK(fabsf(n.focus.y - n.prev_focus.y - 50 * SIM_DT_S) < 1e-4f, "prev_focus is one step back");
    return failures;
}

static int32_t test_noise_scene_topdown_brightness_is_the_field(void) {
    int32_t failures = 0;
    NoiseScene n;
    noise_scene_init(&n, SEED);
    Scene lens = { .view = VIEW_TOPDOWN, .camera = { .cells_per_metre = CELLS_PER_METRE } };
    ViewOut out;
    if (!view_out_init(&out, COLS, ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    noise_scene_draw(&n, &lens, 1.0f, &out);
    bool matches = true;
    for (int32_t row = 0; row < out.world.rows; row++) {
        for (int32_t col = 0; col < out.world.cols; col++) {
            Vec2 at = { ((float)(col - out.world.cols / 2) + 0.5f) / CELLS_PER_METRE,
                        -((float)(row - out.world.rows / 2) + 0.5f) * CELL_ASPECT /
                            CELLS_PER_METRE };
            uint8_t drawn = out.world.cells[col + row * out.world.cols].r;
            matches = matches && abs((int32_t)drawn - level_of(noise_scene_value(&n, at))) <= 1;
        }
    }
    CHECK(matches, "every cell's brightness is the field at that cell's centre, north up");
    CHECK(out.scroll.x == 0 && out.scroll.y == 0,
          "no sub-cell scroll with the focus at the origin");
    view_out_free(&out);
    return failures;
}

static int32_t test_noise_scene_side_profile_is_the_field(void) {
    int32_t failures = 0;
    NoiseScene n;
    noise_scene_init(&n, SEED);
    Scene lens = { .view = VIEW_SIDE, .camera = { .cells_per_metre = CELLS_PER_METRE } };
    ViewOut out;
    if (!view_out_init(&out, COLS, 60)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    noise_scene_draw(&n, &lens, 1.0f, &out);
    bool matches = true;
    for (int32_t col = 0; col < out.world.cols; col++) {
        Vec2 at = { ((float)(col - out.world.cols / 2) + 0.5f) / CELLS_PER_METRE, 0 };
        int32_t inked = 0;
        for (int32_t row = 0; row < out.world.rows; row++) {
            inked += out.world.cells[col + row * out.world.cols].r != 0;
        }
        /* 12 m at 4 rows per metre for field value 1, on 3 rows of base */
        float expected_rows = noise_scene_value(&n, at) * 48 + 3;
        matches = matches && fabsf((float)inked - expected_rows) <= 1;
    }
    CHECK(matches, "each column stands as tall as the field at the focus's y");
    view_out_free(&out);
    return failures;
}

static int32_t test_noise_scene_draw_is_repeatable_and_seeded(void) {
    int32_t failures = 0;
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        CHECK(drawn_hash(SEED, (ViewKind)v) == drawn_hash(SEED, (ViewKind)v),
              "the same seed draws the same grid");
        CHECK(drawn_hash(SEED, (ViewKind)v) != drawn_hash(SEED + 1, (ViewKind)v),
              "another seed draws another field");
    }
    return failures;
}

static int32_t test_noise_scene_caption_names_the_field(void) {
    int32_t failures = 0;
    NoiseScene n;
    noise_scene_init(&n, SEED);
    Grid g;
    if (!grid_init(&g, COLS, ROWS)) {
        CHECK(false, "grid_init");
        return failures;
    }
    noise_scene_draw_caption(&n, &g);
    const Cell *caption = g.cells + 1 + 4 * g.cols; /* column 1 of row 4, under the HUD lines */
    CHECK(caption[0].glyph == 'f' - GLYPH_FIRST && caption[3].glyph == '2' - GLYPH_FIRST,
          "the caption starts with the name of the field, fbm2");
    grid_free(&g);
    return failures;
}

/* the grey level the scene gives a field value (50 at 0, 235 at 1) */
static uint8_t level_of(float value) {
    return (uint8_t)lerpf(50.0f, 235.0f, value);
}

static uint32_t drawn_hash(uint32_t seed, ViewKind view) {
    NoiseScene n;
    noise_scene_init(&n, seed);
    Input north_east = { .move = { 0.6f, 0.8f } };
    for (int32_t i = 0; i < 90; i++) {
        noise_scene_step(&n, &north_east);
    }
    Scene lens = { .view = view, .camera = { .cells_per_metre = CELLS_PER_METRE } };
    ViewOut out;
    if (!view_out_init(&out, COLS, ROWS)) {
        return 0;
    }
    noise_scene_draw(&n, &lens, 0.5f, &out);
    uint32_t hash = grid_hash(&out.world);
    view_out_free(&out);
    return hash;
}
