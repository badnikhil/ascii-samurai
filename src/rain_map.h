/* rain_map: what a drop meets under each cell of the box: the land, the sea, the solid things and
 * the covers (the fields of Rain from `has_map` on). Only for rain.c. */
#ifndef RAIN_MAP_H
#define RAIN_MAP_H
#include <stdint.h>

#include "rain.h"
#include "vec.h"

#define RAIN_NOTHING_M -1e9f /* no cover over that cell */

/* The box goes with her in whole cells; only what comes into it is looked at anew. */
void rain_map_follow(Rain *rain, const RainAround *around);
Vec2 rain_map_middle(int32_t ix, int32_t iy); /* of a cell of the world */

static inline int32_t rain_map_index(int32_t ix, int32_t iy) {
    return (ix & (RAIN_CELLS - 1)) + (iy & (RAIN_CELLS - 1)) * RAIN_CELLS;
}

static inline int32_t rain_map_at(float x_m, float y_m) {
    return rain_map_index(floor_to_i32(x_m * (1 / RAIN_CELL_M)),
                          floor_to_i32(y_m * (1 / RAIN_CELL_M)));
}
#endif
