#include "bench.h"

#include "sky_draw.h"

#define SKY_DRAW_BUDGET_US 80
#define QUARTER_MOON_DAY 179

/* sunset with a half moon: both discs are up */
BENCH(sky_draw_side, "sky_draw_side (sun and moon up)", BENCH_PART, SKY_DRAW_BUDGET_US) {
    ViewOut out;
    if (!view_out_init(&out, 320, 90)) {
        return; /* timed nothing: the run fails */
    }
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, QUARTER_MOON_DAY, 18.5 * CLOCK_HOUR_S);
    const ViewFrame frame = { .cols = out.sky.cols, .rows = out.sky.rows };
    while (bench_next_frame(bench)) {
        clock_step(&clock);
        const SkyLight light = sky_light_at(&clock);
        bench_begin(bench);
        sky_draw_side(&light, &frame, &out);
        bench_end(bench);
    }
    view_out_free(&out);
}
