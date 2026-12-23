#include "bench.h"

#include "far_land.h"
#include "sim.h"

#define FAR_LAND_BUDGET_US 60

/* on the plain by the southern bay: all of the island lies before her */
BENCH(far_land_draw_side, "far_land_draw_side (island)", BENCH_PART, FAR_LAND_BUDGET_US) {
    static Terrain island;
    static SkyAir air;
    if (!terrain_init(&island, ISLAND_POSTS, ISLAND_POSTS) || !terrain_generate(&island, 7)) {
        return; /* timed nothing: the run fails */
    }
    const Vec3 her = { ISLAND_HOME_X_M, ISLAND_HOME_Y_M, 0 };
    ViewFrame frame = { .cols = 321, .rows = 91, .focus = her };
    frame.focus_ground_m = terrain_height(&island, her.x, her.y);
    while (bench_next_frame(bench)) {
        frame.focus.x += 0.1f; /* the land comes from new places, as when she runs */
        frame.slab_far_y_m = frame.focus.y + SLAB_FAR_M;
        bench_begin(bench);
        far_land_draw_side(&island, &frame, &air);
        bench_end(bench);
    }
    terrain_shutdown(&island);
}
