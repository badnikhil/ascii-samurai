/* The debug overlay at its most expensive: the full panel with a filled history, laid out
 * every frame into the 160x45 overlay grid. Drawn only while F1 shows it, so it is not part
 * of the frame totals. */
#include "bench.h"

#include "hud.h"

#define HUD_COLS 160 /* 1920 / 12 */
#define HUD_ROWS 45  /* 1080 / 24 */
#define HUD_DRAW_BUDGET_US 50.0

BENCH(hud_draw, "hud_draw full panel", BENCH_OFF_FRAME, HUD_DRAW_BUDGET_US) {
    Grid grid;
    HudStats stats;
    HudInfo info = { .renderer = "NVIDIA GeForce RTX 2050",
                     .gl_version = "4.3",
                     .view_name = "topdown",
                     .display_period_ms = 6.94f,
                     .cols_per_m = 16,
                     .cam_x_m = 48,
                     .cam_y_m = 64,
                     .step = 300,
                     .seed = 7,
                     .sim_time_s = 5,
                     .entities = 1,
                     .scene_name = "core",
                     .pace = "running",
                     .clock = { .day_s = 43200, .day_of_year = 355, .year = 1, .time_scale = 60 },
                     .key_lines = { "P pause   . one step   , slow motion   [ ] hour   - = day",
                                    "F5 start   F6 hill top   F7 south-west edge" } };
    if (!grid_init(&grid, HUD_COLS, HUD_ROWS)) {
        return; /* timed nothing: the run fails */
    }
    hud_stats_init(&stats);
    while (bench_next_frame(bench)) {
        hud_stats_record(&stats, (HudSample){ 6.9f, 0.3f, 0.5f, 0.2f, 0.3f });
        bench_begin(bench);
        hud_draw(&grid, HUD_FULL, &stats, &info);
        bench_end(bench);
    }
    grid_free(&grid);
}
