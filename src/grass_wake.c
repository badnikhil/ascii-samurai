#include "grass_wake.h"

#include "clock.h"

/* nothing goes this far in a step: it is another body, or was set down elsewhere */
#define HOP_M 1.0f
#define WAKE_S ((GRASS_PATH_STEPS - 2) * SIM_DT_S) /* a blade that long after is its own again */

static int32_t nearest_step(const GrassWake *wake, Vec2 foot_m);
static float swing_left(float age_s, float frequency_rad_s);

GrassWake grass_wake_of(const Grass *grass, int32_t nth, float before_s) {
    const GrassObstacle now = grass_obstacle_before(grass->obstacles[nth], before_s);
    GrassWake wake = { .now = now, .before_s = before_s, .min_m = now.at_m, .max_m = now.at_m };
    GrassPlace place = { now.at_m, now.centre_up_m };
    while (true) {
        wake.x[wake.steps] = place.at_m.x;
        wake.y[wake.steps] = place.at_m.y;
        wake.centre_up_m[wake.steps++] = place.centre_up_m;
        wake.min_m = (Vec2){ fminf(wake.min_m.x, place.at_m.x), fminf(wake.min_m.y, place.at_m.y) };
        wake.max_m = (Vec2){ fmaxf(wake.max_m.x, place.at_m.x), fmaxf(wake.max_m.y, place.at_m.y) };
        const uint32_t step = (grass->step - (uint32_t)wake.steps) % GRASS_PATH_STEPS;
        if (wake.steps == GRASS_PATH_STEPS || nth >= grass->path_count[step] ||
            vec2_len(vec2_sub(grass->path[step][nth].at_m, place.at_m)) > HOP_M) {
            break;
        }
        place = grass->path[step][nth];
    }
    if (wake.min_m.x == wake.max_m.x && wake.min_m.y == wake.max_m.y) {
        wake.steps = 1; /* it lies still: the first of equal places is the nearest */
    }
    return wake;
}

Vec2 grass_lean_in_wake(const GrassWake *wake, const GrassRod *rod, float full_length_m) {
    if (wake->steps == 1) {
        return rod->lean_rad;
    }
    const int32_t step = nearest_step(wake, rod->foot_m);
    const float age_s = (float)step * SIM_DT_S - wake->before_s;
    if (step == 0 || age_s >= WAKE_S) {
        return rod->lean_rad;
    }
    GrassObstacle then = wake->now;
    then.at_m = (Vec2){ wake->x[step], wake->y[step] };
    then.centre_up_m = wake->centre_up_m[step];
    const Vec2 bent = grass_lean_beside(rod, &then);
    const float frequency = grass_frequency_rad_s(rod->length_m, full_length_m);
    return vec2_lerp(rod->lean_rad, bent, swing_left(age_s, frequency));
}

uint64_t grass_wakes_beside_row(const GrassWake *wakes, int32_t count, int32_t iy) {
    const float y = ground_cell_centre((GroundCell){ 0, iy }).y;
    uint64_t beside = 0;
    for (int32_t i = 0; i < count; i++) {
        const float reach_m = wakes[i].now.radius_m + GRASS_TALLEST_M + GROUND_CELL_M;
        beside |= (uint64_t)(y > wakes[i].min_m.y - reach_m && y < wakes[i].max_m.y + reach_m) << i;
    }
    return beside;
}

/* the last one of those where it was nearest to the foot of the blade */
static int32_t nearest_step(const GrassWake *wake, Vec2 foot_m) {
    int32_t nearest = 0;
    float least_sq = INFINITY;
    for (int32_t i = 0; i < wake->steps; i++) {
        const float x = wake->x[i] - foot_m.x, y = wake->y[i] - foot_m.y;
        const float distance_sq = x * x + y * y;
        nearest = distance_sq < least_sq ? i : nearest;
        least_sq = fminf(least_sq, distance_sq);
    }
    return nearest;
}

/* of the way that it was pushed: 1 as it is let go, below 0 past upright, and nothing in the end */
static float swing_left(float age_s, float frequency_rad_s) {
    const float fade = 1 - age_s / WAKE_S;
    return cosf(frequency_rad_s * age_s) * fade * fade;
}
