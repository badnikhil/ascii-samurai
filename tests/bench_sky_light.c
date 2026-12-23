#include "bench.h"

#include "sky_light.h"

#define BATCH_CALLS 100 /* one call is near the clock's own cost */
#define CALL_BUDGET_US 2.0

/* an evening, so the sun, the twilight and the moon all have to be worked out */
BENCH(sky_light, "100 x sky_light_at (dusk)", BENCH_OFF_FRAME, BATCH_CALLS *CALL_BUDGET_US) {
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, 186, 19 * CLOCK_HOUR_S);
    while (bench_next_frame(bench)) {
        bench_begin(bench);
        for (int32_t i = 0; i < BATCH_CALLS; i++) {
            clock_step(&clock);
            SkyLight light = sky_light_at(&clock);
            bench_keep(&light);
        }
        bench_end(bench);
    }
}
