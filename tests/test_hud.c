#include "selftest.h"

#include <math.h>
#include <string.h>

#include "check.h"
#include "hud.h"
#include "scene.h"
#include "view.h"

#define HUD_COLS 160 /* 1920 / 12 */
#define HUD_ROWS 45  /* 1080 / 24 */
#define TINY_COLS 8
#define TINY_ROWS 3
#define EPS 1e-3f

static int32_t test_bar_cells(void);
static int32_t test_budget_colours(void);
static int32_t test_frame_colours(void);
static int32_t test_spark_levels(void);
static int32_t test_stats_constant_input(void);
static int32_t test_stats_worst_and_age(void);
static int32_t test_full_panel_layout(void);
static int32_t test_compact_layout(void);
static int32_t test_tiny_grid_does_not_overflow(void);
static int32_t test_world_hash_unchanged_by_hud(void);
static bool same_rgb(Rgb a, Rgb b);
static int32_t count_glyph(const Grid *g, uint8_t glyph);
static HudInfo info_fixture(void);

int32_t test_hud_run(void) {
    return test_bar_cells() + test_budget_colours() + test_frame_colours() + test_spark_levels() +
           test_stats_constant_input() + test_stats_worst_and_age() + test_full_panel_layout() +
           test_compact_layout() + test_tiny_grid_does_not_overflow() +
           test_world_hash_unchanged_by_hud();
}

static int32_t test_bar_cells(void) {
    int32_t failures = 0;
    CHECK(hud_bar_cells(2.0f, 4.0f, 24) == 12, "2 ms of a 4 ms budget fills half the bar");
    CHECK(hud_bar_cells(0, 4.0f, 24) == 0, "zero work: empty bar");
    CHECK(hud_bar_cells(9.0f, 4.0f, 24) == 24, "over budget clamps to the full bar");
    return failures;
}

static int32_t test_budget_colours(void) {
    int32_t failures = 0;
    CHECK(same_rgb(hud_budget_colour(1.9f, 4.0f), HUD_GOOD), "under half the budget is green");
    CHECK(same_rgb(hud_budget_colour(2.1f, 4.0f), HUD_WARN), "over half is amber");
    CHECK(same_rgb(hud_budget_colour(4.5f, 4.0f), HUD_BAD), "over budget is red");
    return failures;
}

static int32_t test_frame_colours(void) {
    int32_t failures = 0;
    CHECK(same_rgb(hud_frame_colour(6.9f, 6.94f), HUD_GOOD),
          "a vsynced frame at the period is green");
    CHECK(same_rgb(hud_frame_colour(10.0f, 6.94f), HUD_WARN), "a missed vsync is amber");
    CHECK(same_rgb(hud_frame_colour(20.0f, 6.94f), HUD_BAD), "three periods is red");
    return failures;
}

static int32_t test_spark_levels(void) {
    int32_t failures = 0;
    CHECK(hud_spark_level(0, 4.0f) == 0, "nothing drawn for zero");
    CHECK(hud_spark_level(0.1f, 4.0f) == 1, "any work shows at least one eighth");
    CHECK(hud_spark_level(2.0f, 4.0f) == 4, "half the budget is half the cell");
    CHECK(hud_spark_level(4.0f, 4.0f) == 8, "the budget fills the cell");
    CHECK(hud_spark_level(9.0f, 4.0f) == 8, "over budget clamps");
    return failures;
}

static int32_t test_stats_constant_input(void) {
    int32_t failures = 0;
    HudStats s;
    hud_stats_init(&s);
    HudSample sample = { 6.94f, 0.5f, 1.0f, 0.25f, 0.4f };
    for (int32_t i = 0; i < 300; i++) {
        hud_stats_record(&s, sample);
    }
    CHECK(fabsf(s.frame_ms - 6.94f) < EPS && fabsf(s.gpu_ms - 0.4f) < EPS,
          "the mean of a constant is it");
    CHECK(fabsf(s.fps - 1000.0f / 6.94f) < 0.01f, "fps is 1000 over the frame time");
    CHECK(fabsf(hud_stats_work_ms(&s) - 1.75f) < EPS, "work is step + draw + upload");
    return failures;
}

static int32_t test_stats_worst_and_age(void) {
    int32_t failures = 0;
    HudStats s;
    hud_stats_init(&s);
    HudSample quiet = { 7, 0.2f, 0.3f, 0.1f, 0 }, spike = { 7, 3.0f, 0.3f, 0.1f, 0 };
    for (int32_t i = 0; i < 50; i++) {
        hud_stats_record(&s, quiet);
    }
    hud_stats_record(&s, spike);
    for (int32_t i = 0; i < 10; i++) {
        hud_stats_record(&s, quiet);
    }
    int32_t age;
    float worst = hud_stats_worst_ms(&s, &age);
    CHECK(fabsf(worst - 3.4f) < EPS && age == 10, "the spike is the worst, ten frames ago");
    for (int32_t i = 0; i < HUD_HISTORY; i++) {
        hud_stats_record(&s, quiet);
    }
    CHECK(fabsf(hud_stats_worst_ms(&s, &age) - 0.6f) < EPS,
          "the spike leaves the history after 120 frames");
    return failures;
}

static int32_t test_full_panel_layout(void) {
    int32_t failures = 0;
    Grid g;
    if (!grid_init(&g, HUD_COLS, HUD_ROWS)) {
        CHECK(false, "grid_init");
        return failures;
    }
    HudStats s;
    hud_stats_init(&s);
    hud_stats_record(&s, (HudSample){ 6.94f, 0.5f, 1.0f, 0.5f, 0.4f }); /* work 2.0 of 4.0 ms */
    HudInfo info = info_fixture();
    hud_draw(&g, HUD_FULL, &s, &info);
    CHECK(g.cells[1 + 1 * g.cols].glyph == GLYPH_BOX_TL,
          "the panel's top-left corner is at (1, 1)");
    CHECK(count_glyph(&g, GLYPH_BOX_TL) == 1 && count_glyph(&g, GLYPH_BOX_BR) == 1, "one box");
    CHECK(count_glyph(&g, GLYPH_BLOCK_8) == HUD_BAR_W / 2,
          "the work bar is half filled at 2 of 4 ms");
    CHECK(count_glyph(&g, GLYPH_PLATE) > 0, "a plate darkens the world behind the panel");
    bool legend = false;
    for (int32_t c = 0; c < g.cols; c++) {
        legend = legend || g.cells[c + (g.rows - 1) * g.cols].glyph == 'W' - GLYPH_FIRST;
    }
    CHECK(legend, "the key legend sits on the bottom row");
    grid_free(&g);
    return failures;
}

static int32_t test_compact_layout(void) {
    int32_t failures = 0;
    Grid g;
    if (!grid_init(&g, HUD_COLS, HUD_ROWS)) {
        CHECK(false, "grid_init");
        return failures;
    }
    HudStats s;
    hud_stats_init(&s);
    hud_stats_record(&s, (HudSample){ 6.94f, 0.5f, 1.0f, 0.5f, 0.4f });
    HudInfo info = info_fixture();
    hud_draw(&g, HUD_COMPACT, &s, &info);
    int32_t ink_left = 0, ink_right = 0;
    for (int32_t c = 0; c < g.cols; c++) {
        bool ink = g.cells[c].glyph != GLYPH_NONE && g.cells[c].glyph != GLYPH_PLATE;
        ink_left += ink && c < g.cols / 2;
        ink_right += ink && c >= g.cols / 2;
    }
    CHECK(ink_left == 0 && ink_right > 0, "the compact line sits top right");
    CHECK(count_glyph(&g, GLYPH_BOX_TL) == 0, "no panel in compact mode");
    grid_free(&g);
    return failures;
}

static int32_t test_tiny_grid_does_not_overflow(void) {
    int32_t failures = 0;
    Grid g;
    if (!grid_init(&g, TINY_COLS, TINY_ROWS)) {
        CHECK(false, "grid_init");
        return failures;
    }
    HudStats s;
    hud_stats_init(&s);
    HudInfo info = info_fixture();
    hud_draw(&g, HUD_FULL, &s, &info); /* every put clips; nothing to see but no crash */
    hud_draw(&g, HUD_COMPACT, &s, &info);
    CHECK(g.cols == TINY_COLS && g.rows == TINY_ROWS, "the grid is intact after clipped draws");
    grid_free(&g);
    return failures;
}

static int32_t test_world_hash_unchanged_by_hud(void) {
    int32_t failures = 0;
    Scene scene;
    if (!scene_init(&scene, &(SimConfig){ .seed = 7 }, VIEW_TOPDOWN, 8)) {
        CHECK(false, "scene_init");
        return failures;
    }
    ViewOut out;
    Grid hud;
    if (!view_out_init(&out, 40, 20) || !grid_init(&hud, HUD_COLS, HUD_ROWS)) {
        CHECK(false, "fixtures");
        scene_shutdown(&scene);
        return failures;
    }
    scene_draw(&scene, 1.0f, &out);
    uint32_t before = grid_hash(&out.world) ^ grid_hash(&out.fine);
    HudStats s;
    hud_stats_init(&s);
    HudInfo info = info_fixture();
    hud_draw(&hud, HUD_FULL, &s, &info);
    CHECK(before == (grid_hash(&out.world) ^ grid_hash(&out.fine)),
          "the HUD never touches the world grids");
    grid_free(&hud);
    view_out_free(&out);
    scene_shutdown(&scene);
    return failures;
}

static bool same_rgb(Rgb a, Rgb b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

static int32_t count_glyph(const Grid *g, uint8_t glyph) {
    int32_t n = 0;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        n += g->cells[i].glyph == glyph;
    }
    return n;
}

static HudInfo info_fixture(void) {
    return (HudInfo){ "AMD Radeon Graphics", "4.6", "topdown", 6.94f, 8, 48, 64, 300, 7, 5, 1 };
}
