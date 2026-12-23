/* grass_wake: the single blades that a body let go. The simulation knows the sway of a tuft, but a
 * blade that its tuft would leave in the way of a leg is bent aside in the picture alone, and when
 * the leg is gone it has no motion of its own to come back with. So the picture remembers where the
 * bodies have just been: a blade is let go from the lean that it had when the body was next to it,
 * and swings back from there at its own frequency, a little past where its tuft holds it. */
#ifndef GRASS_WAKE_H
#define GRASS_WAKE_H
#include "grass.h"
#include "grass_contact.h"

typedef struct {
    GrassObstacle now; /* where it is in the picture */
    float before_s;    /* how long before the last step that is */
    int32_t steps;     /* of its path: [0] is now, [1] the step before the last one, and so on */
    float x[GRASS_PATH_STEPS], y[GRASS_PATH_STEPS], centre_up_m[GRASS_PATH_STEPS];
    Vec2 min_m, max_m; /* around the path */
} GrassWake;

/* of grass->obstacles[nth] */
GrassWake grass_wake_of(const Grass *grass, int32_t nth, float before_s);
/* how a blade leans that would lean like rod->lean_rad if nothing had been there */
Vec2 grass_lean_in_wake(const GrassWake *wake, const GrassRod *rod, float full_length_m);
/* the wakes that can reach a blade of a row of cells, a bit each */
uint64_t grass_wakes_beside_row(const GrassWake *wakes, int32_t count, int32_t iy);

/* and those among them that can reach a blade of this cell */
static inline uint64_t grass_wakes_beside(const GrassWake *wakes, GroundCell cell,
                                          uint64_t of_row) {
    const float x = ground_cell_centre(cell).x;
    uint64_t beside = 0;
    for (uint64_t left = of_row; left != 0; left &= left - 1) {
        const int32_t i = __builtin_ctzll(left);
        const float reach_m = wakes[i].now.radius_m + GRASS_TALLEST_M + GROUND_CELL_M;
        beside |= (uint64_t)(x > wakes[i].min_m.x - reach_m && x < wakes[i].max_m.x + reach_m) << i;
    }
    return beside;
}

/* and those among them that can reach the blade itself: its foot is no farther from the way they
 * took than it is long */
static inline uint64_t grass_wakes_in_reach(const GrassWake *wakes, const GrassRod *rod,
                                            uint64_t of_batch) {
    uint64_t in_reach = 0;
    for (uint64_t left = of_batch; left != 0; left &= left - 1) {
        const int32_t i = __builtin_ctzll(left);
        const GrassWake *wake = &wakes[i];
        const float reach_m = wake->now.radius_m + rod->length_m;
        const bool is_near =
            (rod->foot_m.x > wake->min_m.x - reach_m) & (rod->foot_m.x < wake->max_m.x + reach_m) &
            (rod->foot_m.y > wake->min_m.y - reach_m) & (rod->foot_m.y < wake->max_m.y + reach_m);
        in_reach |= (uint64_t)is_near << i;
    }
    return in_reach;
}
#endif
