/* grass_trail: how trodden grass is kept, a byte for how much of a tuft lies and one for which
 * way, and the arithmetic of calendar and strips that goes with it. The share that lies is stored
 * as a logarithm: it falls exponentially, so a level less per tick is all that rising takes, and
 * ground that slept ends up like ground that was stepped, to within a level. */
#ifndef GRASS_TRAIL_H
#define GRASS_TRAIL_H
#include <math.h>
#include <stdint.h>

#include "grass.h"
#include "ground.h"
#include "vec.h"

#define GRASS_LEVELS_PER_E 64.0f                 /* levels over which the share falls to 1 / e */
#define GRASS_LEVEL_MAX 255                      /* level where all shoots lie, share = 1 */
#define GRASS_FALLS_PER_STEP 0.02f               /* share of a tuft that a tread brings down */
#define GRASS_WAY_CODES 256                      /* direction steps in one full turn */
#define GRASS_CELL_HALF_M (0.5f * GROUND_CELL_M) /* half a ground cell, m */

/* log-encoded share of lying shoots in [0, 1]; below level 1 gives 0 so 0 stays exact */
static inline uint8_t grass_lying_level(float share) {
    if (!(share > 0.0f)) {
        return 0;
    }
    if (share >= 1.0f) {
        return GRASS_LEVEL_MAX;
    }
    const int32_t level =
        (int32_t)roundf((float)GRASS_LEVEL_MAX + GRASS_LEVELS_PER_E * logf(share));
    return level < 1 ? 0 : (uint8_t)level;
}

static inline float grass_lying_share(uint8_t level) {
    if (level == 0) {
        return 0.0f;
    }
    return expf(((float)level - (float)GRASS_LEVEL_MAX) / GRASS_LEVELS_PER_E);
}

/* The share of a tuft that is seen lying `ago` steps before the last one: the shoots that a tread
 * lays go down one after the other, though it counts as done at once. */
static inline float grass_share_down(uint8_t level, const GrassTrodden *mark, uint32_t step,
                                     float ago) {
    const float share = grass_lying_share(level);
    const float falling = (float)(step - mark->falls_from_step) - ago;
    return mark->falls_from_step == 0
               ? share
               : fminf(share, mark->down_before + GRASS_FALLS_PER_STEP * fmaxf(falling, 0));
}

/* angle in 1/256 turns counter-clockwise from east; cast to uint8_t wraps negative steps */
static inline uint8_t grass_way_code(Vec2 way) {
    const float turns = atan2f(way.y, way.x) / TAU_F;
    return (uint8_t)(int32_t)roundf(turns * (float)GRASS_WAY_CODES);
}

static inline Vec2 grass_way(uint8_t code) {
    const float angle_rad = (float)code * (TAU_F / (float)GRASS_WAY_CODES);
    return (Vec2){ cosf(angle_rad), sinf(angle_rad) };
}

/* whole ticks in (from_day, to_day]; 0 when the calendar was set back */
static inline int32_t grass_ticks_between(double from_day, double to_day, double ticks_per_day) {
    const double ticks = floor(to_day * ticks_per_day) - floor(from_day * ticks_per_day);
    return ticks > 0 ? (int32_t)ticks : 0;
}

/* the part of a cell under a strip that passes its middle at distance_m. Neighbouring cells share
 * a strip without loss, so a narrow track is as strong on a border as in the middle of a cell. */
static inline float grass_strip_share(float distance_m, float half_width_m) {
    const float lo_m = clampf(distance_m - half_width_m, -GRASS_CELL_HALF_M, GRASS_CELL_HALF_M);
    const float hi_m = clampf(distance_m + half_width_m, -GRASS_CELL_HALF_M, GRASS_CELL_HALF_M);
    return (hi_m - lo_m) / GROUND_CELL_M;
}
#endif
