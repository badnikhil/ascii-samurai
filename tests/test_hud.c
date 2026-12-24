#include "check.h"

#include <stdio.h>
#include <string.h>

#include "hud.h"
#include "scene.h"
#include "view.h"

#define HUD_COLS 160 /* 1920 / 12 */
#define HUD_ROWS 45  /* 1080 / 24 */
#define TINY_COLS 8
#define TINY_ROWS 3
#define BAR_W 24
#define PERIOD_144HZ_MS 6.94f
#define EPS_MS 1e-3

typedef struct {
    Grid grid;
    HudStats stats;
    HudInfo info;
} Panel;

/* work = step + draw + upload = 2.0 of the 4.0 ms budget */
static const HudSample HALF_BUDGET_FRAME = { PERIOD_144HZ_MS, 0.5f, 1.0f, 0.5f, 0.4f };

static bool panel_setup(Panel *fixture);
static void panel_teardown(Panel *fixture);
static bool same_rgb(Rgb a, Rgb b);
static int32_t count_glyph(const Grid *grid, uint8_t glyph);
static bool has_text(const Grid *grid, const char *text);
static bool has_text_in_row(const Grid *grid, int32_t row, const char *text);

FIXTURE(Panel, panel_setup, panel_teardown)

TEST(bar_fills_in_proportion_to_the_budget_and_clamps) {
    CHECK_INT(hud_bar_cells(2.0f, HUD_BUDGET_MS, BAR_W), BAR_W / 2);
    CHECK_INT(hud_bar_cells(0, HUD_BUDGET_MS, BAR_W), 0);
    CHECK_INT(hud_bar_cells(9.0f, HUD_BUDGET_MS, BAR_W), BAR_W);
}

TEST(budget_colour_is_green_under_half_amber_under_red_over) {
    CHECK(same_rgb(hud_budget_colour(1.9f, HUD_BUDGET_MS), HUD_GOOD));
    CHECK(same_rgb(hud_budget_colour(2.1f, HUD_BUDGET_MS), HUD_WARN));
    CHECK(same_rgb(hud_budget_colour(4.5f, HUD_BUDGET_MS), HUD_BAD));
}

TEST(frame_colour_is_green_at_the_period_amber_on_a_missed_vsync_red_at_three) {
    CHECK(same_rgb(hud_frame_colour(6.9f, PERIOD_144HZ_MS), HUD_GOOD));
    CHECK(same_rgb(hud_frame_colour(10.0f, PERIOD_144HZ_MS), HUD_WARN));
    CHECK(same_rgb(hud_frame_colour(20.0f, PERIOD_144HZ_MS), HUD_BAD));
}

TEST(spark_level_is_zero_for_no_work_and_at_least_one_for_any) {
    CHECK_INT(hud_spark_level(0, HUD_BUDGET_MS), 0);
    CHECK_INT(hud_spark_level(0.1f, HUD_BUDGET_MS), 1);
}

TEST(spark_level_is_in_eighths_of_the_budget_and_clamps) {
    CHECK_INT(hud_spark_level(2.0f, HUD_BUDGET_MS), HUD_SPARK_LEVELS / 2);
    CHECK_INT(hud_spark_level(4.0f, HUD_BUDGET_MS), HUD_SPARK_LEVELS);
    CHECK_INT(hud_spark_level(9.0f, HUD_BUDGET_MS), HUD_SPARK_LEVELS);
}

TEST(stats_of_a_constant_frame_are_that_frame) {
    HudStats stats;
    hud_stats_init(&stats);
    HudSample sample = { PERIOD_144HZ_MS, 0.5f, 1.0f, 0.25f, 0.4f };
    for (int32_t i = 0; i < 300; i++) {
        hud_stats_record(&stats, sample);
    }
    CHECK_NEAR(stats.frame_ms, PERIOD_144HZ_MS, EPS_MS);
    CHECK_NEAR(stats.gpu_ms, 0.4f, EPS_MS);
    CHECK_NEAR(stats.fps, 1000.0f / PERIOD_144HZ_MS, 0.01);
    CHECK_NEAR(hud_stats_work_ms(&stats), 1.75f, EPS_MS); /* step + draw + upload */
}

TEST(worst_frame_is_the_spike_until_it_leaves_the_history) {
    HudStats stats;
    hud_stats_init(&stats);
    HudSample quiet = { 7, 0.2f, 0.3f, 0.1f, 0 }, spike = { 7, 3.0f, 0.3f, 0.1f, 0 };
    for (int32_t i = 0; i < 50; i++) {
        hud_stats_record(&stats, quiet);
    }
    hud_stats_record(&stats, spike);
    for (int32_t i = 0; i < 10; i++) {
        hud_stats_record(&stats, quiet);
    }
    int32_t frames_ago = 0;
    CHECK_NEAR(hud_stats_worst_ms(&stats, &frames_ago), 3.4f, EPS_MS);
    CHECK_INT(frames_ago, 10);
    for (int32_t i = 0; i < HUD_HISTORY; i++) {
        hud_stats_record(&stats, quiet);
    }
    CHECK_NEAR(hud_stats_worst_ms(&stats, &frames_ago), 0.6f, EPS_MS);
}

TEST_F(Panel, full_panel_is_one_box_with_its_corner_at_1_1) {
    hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
    CHECK_INT(fixture->grid.cells[1 + 1 * fixture->grid.cols].glyph, GLYPH_BOX_TL);
    CHECK_INT(count_glyph(&fixture->grid, GLYPH_BOX_TL), 1);
    CHECK_INT(count_glyph(&fixture->grid, GLYPH_BOX_BR), 1);
}

TEST_F(Panel, full_panel_work_bar_is_half_filled_at_half_the_budget) {
    hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
    CHECK_INT(count_glyph(&fixture->grid, GLYPH_BLOCK_8), HUD_BAR_W / 2);
}

TEST_F(Panel, full_panel_darkens_the_world_behind_it_with_a_plate) {
    hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
    CHECK(count_glyph(&fixture->grid, GLYPH_PLATE) > 0);
}

/* whatever its height is: the last row of the box is above it and nothing is on it */
TEST_F(Panel, panel_end_row_is_the_first_free_row_under_the_box) {
    const Grid *grid = &fixture->grid;
    hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
    const int32_t end = hud_panel_end_row(grid);
    REQUIRE(end > 1 && end < grid->rows);
    CHECK_INT(grid->cells[1 + (end - 1) * grid->cols].glyph, GLYPH_BOX_BL);
    int32_t inked = 0;
    for (int32_t col = 0; col < grid->cols; col++) {
        inked += grid->cells[col + end * grid->cols].glyph != GLYPH_NONE;
    }
    CHECK_INT(inked, 0);
    hud_draw(&fixture->grid, HUD_COMPACT, &fixture->stats, &fixture->info);
    CHECK_INT(hud_panel_end_row(grid), 0);
}

TEST_F(Panel, full_panel_puts_the_key_legend_on_the_bottom_row) {
    const Grid *grid = &fixture->grid;
    hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
    int32_t legend_w_keys = 0;
    for (int32_t col = 0; col < grid->cols; col++) {
        legend_w_keys +=
            grid->cells[col + (grid->rows - 1) * grid->cols].glyph == 'W' - GLYPH_FIRST;
    }
    CHECK(legend_w_keys > 0);
}

TEST_F(Panel, full_panel_shows_the_calendar_and_the_light_at_any_size) {
    hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
    CHECK(has_text(&fixture->grid, "core"));
    CHECK(has_text(&fixture->grid, "slow motion"));
    CHECK(has_text(&fixture->grid, "21:05:30 x600"));
    CHECK(has_text(&fixture->grid, "-12.3 deg"));
    CHECK(has_text(&fixture->grid, "45.6 deg"));
    CHECK(has_text(&fixture->grid, "50 %"));
    CHECK(has_text(&fixture->grid, "186"));
    CHECK(has_text(&fixture->grid, "105800 lux"));
    CHECK(has_text(&fixture->grid, "15.5 lux"));
    CHECK(has_text(&fixture->grid, "0.0231 lux"));
}

TEST_F(Panel, full_panel_shows_her_sword_and_the_speed_of_its_tip_in_one_row) {
    const Grid *grid = &fixture->grid;
    hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
    int32_t rows = 0;
    for (int32_t row = 0; row < hud_panel_end_row(grid); row++) {
        rows += has_text_in_row(grid, row, "sword") && has_text_in_row(grid, row, "rising cut") &&
                has_text_in_row(grid, row, "tip peak") && has_text_in_row(grid, row, "21.4 m/s");
    }
    CHECK_INT(rows, 1);
    CHECK(has_text_in_row(grid, grid->rows - 1, "J cut   K sheathe"));
    CHECK(has_text_in_row(grid, grid->rows - 1, "C+J low cut"));
    CHECK(has_text_in_row(grid, grid->rows - 1, "Esc menu")); /* and the row is long enough */
}

/* the last row of text stands on the border, and none hangs below it */
TEST_F(Panel, full_panel_is_as_high_as_its_text) {
    const Grid *grid = &fixture->grid;
    hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
    const int32_t border_row = hud_panel_end_row(grid) - 1;
    CHECK(has_text_in_row(grid, border_row - 1, "moon lit"));
    int32_t ink_below = 0;
    for (int32_t col = 0; col < grid->cols; col++) {
        ink_below += grid->cells[col + (border_row + 1) * grid->cols].glyph != GLYPH_NONE;
    }
    CHECK_INT(ink_below, 0);
}

TEST_F(Panel, debug_keys_stand_above_the_legend_only_when_given) {
    const int32_t legend_row = fixture->grid.rows - 1;
    hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
    CHECK(has_text_in_row(&fixture->grid, legend_row, "WASD"));
    CHECK(!has_text(&fixture->grid, "F5 start"));
    snprintf(fixture->info.key_lines[1], HUD_KEY_LINE_CHARS, "F5 start");
    hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
    CHECK(has_text_in_row(&fixture->grid, legend_row - 1, "F5 start"));
}

TEST_F(Panel, full_panel_tells_how_fast_she_goes) {
    hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
    CHECK(has_text(&fixture->grid, "1.35 m/s"));
}

TEST_F(Panel, compact_line_sits_top_right_without_a_panel) {
    const Grid *grid = &fixture->grid;
    hud_draw(&fixture->grid, HUD_COMPACT, &fixture->stats, &fixture->info);
    int32_t ink_left = 0, ink_right = 0;
    for (int32_t col = 0; col < grid->cols; col++) {
        bool ink = grid->cells[col].glyph != GLYPH_NONE && grid->cells[col].glyph != GLYPH_PLATE;
        ink_left += ink && col < grid->cols / 2;
        ink_right += ink && col >= grid->cols / 2;
    }
    CHECK_INT(ink_left, 0);
    CHECK(ink_right > 0);
    CHECK_INT(count_glyph(grid, GLYPH_BOX_TL), 0);
}

/* every put clips; under the sanitizers a write past the grid fails the run */
TEST_F(Panel, grid_smaller_than_the_panel_is_drawn_clipped) {
    Grid tiny;
    REQUIRE(grid_init(&tiny, TINY_COLS, TINY_ROWS));
    hud_draw(&tiny, HUD_FULL, &fixture->stats, &fixture->info);
    hud_draw(&tiny, HUD_COMPACT, &fixture->stats, &fixture->info);
    CHECK_INT(tiny.cols, TINY_COLS);
    CHECK_INT(tiny.rows, TINY_ROWS);
    grid_free(&tiny);
}

TEST_F(Panel, drawing_the_hud_leaves_the_world_grids_alone) {
    Scene scene;
    ViewOut out;
    REQUIRE(scene_init(&scene, &(SceneConfig){ NULL, { .seed = 7 }, VIEW_TOPDOWN, 8 }));
    if (CHECK(view_out_init(&out, 40, 20))) {
        scene_draw(&scene, 1.0f, &out);
        uint32_t before = grid_hash(&out.world) ^ grid_hash(&out.fine);
        hud_draw(&fixture->grid, HUD_FULL, &fixture->stats, &fixture->info);
        CHECK_INT(grid_hash(&out.world) ^ grid_hash(&out.fine), before);
    }
    view_out_free(&out);
    scene_shutdown(&scene);
}

static bool panel_setup(Panel *fixture) {
    hud_stats_init(&fixture->stats);
    hud_stats_record(&fixture->stats, HALF_BUDGET_FRAME);
    fixture->info = (HudInfo){ .renderer = "AMD Radeon Graphics",
                               .gl_version = "4.6",
                               .view_name = "topdown",
                               .display_period_ms = PERIOD_144HZ_MS,
                               .cols_per_m = 8,
                               .hero_x_m = 48,
                               .hero_y_m = 64,
                               .sword_move = "rising cut",
                               .best_tip_mps = 21.44f,
                               .hero_mps = 1.35f,
                               .step = 300,
                               .seed = 7,
                               .sim_time_s = 5,
                               .entities = 1,
                               .scene_name = "core",
                               .pace = "slow motion",
                               .time = { 21, 5, 30 },
                               .day_of_year = 186,
                               .time_scale = 600,
                               .sun_height_deg = -12.34f,
                               .moon_height_deg = 45.6f,
                               .moon_lit = 0.5f,
                               .sun_lux = 105800,
                               .sky_lux = 15.53f,
                               .moon_lux = 0.0231f };
    return grid_init(&fixture->grid, HUD_COLS, HUD_ROWS);
}

static void panel_teardown(Panel *fixture) {
    grid_free(&fixture->grid);
}

static bool same_rgb(Rgb a, Rgb b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

static int32_t count_glyph(const Grid *grid, uint8_t glyph) {
    int32_t count = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        count += grid->cells[i].glyph == glyph;
    }
    return count;
}

/* the text in neighbouring cells of one row, anywhere; its spaces show the plate */
static bool has_text(const Grid *grid, const char *text) {
    const int32_t length = (int32_t)strlen(text);
    for (int32_t i = 0; i <= grid->cols * grid->rows - length; i++) {
        int32_t same = 0;
        while (same < length &&
               grid->cells[i + same].glyph ==
                   (text[same] == ' ' ? GLYPH_PLATE : cell_of(text[same], (Rgb){ 0 }).glyph)) {
            same++;
        }
        if (same == length) {
            return true;
        }
    }
    return false;
}

static bool has_text_in_row(const Grid *grid, int32_t row, const char *text) {
    const Grid one_row = { .cols = grid->cols, .rows = 1, .cells = grid->cells + row * grid->cols };
    return has_text(&one_row, text);
}
