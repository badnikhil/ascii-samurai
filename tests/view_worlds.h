/* view_worlds: the small grounds the view tests draw. Each keeps the terrain's height bounds
 * right, as every writer of heights must. */
#ifndef VIEW_WORLDS_H
#define VIEW_WORLDS_H
#include "world.h"

#define WALL_HEIGHT_M 3.0f
#define WALL_SOUTH_POST 60 /* the wall stands on terrain rows 60..62, right across the map */
#define WALL_NORTH_POST 62

static inline void world_init_level(World *w, float height_m) {
    world_init(w, 1);
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        w->terrain.height[i] = height_m;
    }
    w->terrain.min_height_m = height_m;
    w->terrain.max_height_m = height_m;
}

static inline void world_init_wall(World *w) {
    world_init_level(w, 0);
    for (int32_t y = WALL_SOUTH_POST; y <= WALL_NORTH_POST; y++) {
        for (int32_t x = 0; x < TERRAIN_W; x++) {
            w->terrain.height[x + y * TERRAIN_W] = WALL_HEIGHT_M;
        }
    }
    w->terrain.max_height_m = WALL_HEIGHT_M;
}
#endif
