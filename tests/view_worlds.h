/* view_worlds: the small grounds the view tests draw. Each keeps the terrain's height bounds
 * right, as every writer of heights must. */
#ifndef VIEW_WORLDS_H
#define VIEW_WORLDS_H
#include <math.h>

#include "world.h"

#define WALL_HEIGHT_M 3.0f
#define WALL_SOUTH_POST 60 /* the wall stands on terrain rows 60..62, right across the map */
#define WALL_NORTH_POST 62
#define CLIFF_RUN_M 4.0f

static inline void world_init_level(World *w, float height_m) {
    world_init(w, 1);
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        w->terrain.height[i] = height_m;
    }
    w->terrain.min_height_m = height_m;
    w->terrain.max_height_m = height_m;
}

/* for a frame or a picture in which the ground does not matter */
static inline const World *level_world(void) {
    static World level;
    static bool ready;
    if (!ready) {
        world_init_level(&level, 0);
        ready = true;
    }
    return &level;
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

/* level ground, then a face that climbs to the north from y = from_m, slope metres per metre
 * (negative: it falls away to the north), and level ground again after CLIFF_RUN_M metres */
static inline void world_init_cliff(World *w, float from_m, float slope) {
    world_init_level(w, 0);
    float top_m = fabsf(slope) * CLIFF_RUN_M, base_m = slope < 0 ? top_m : 0;
    for (int32_t y = 0; y < TERRAIN_H; y++) {
        float along_m = clampf((float)y - from_m, 0, CLIFF_RUN_M);
        for (int32_t x = 0; x < TERRAIN_W; x++) {
            w->terrain.height[x + y * TERRAIN_W] = base_m + along_m * slope;
        }
    }
    w->terrain.max_height_m = top_m;
}

/* a plane that climbs to the east (or falls, for a negative slope) and is height_m high at x_m */
static inline void world_init_plane(World *w, float slope, float x_m, float height_m) {
    world_init_level(w, 0);
    for (int32_t i = 0; i < TERRAIN_W * TERRAIN_H; i++) {
        w->terrain.height[i] = height_m + slope * ((float)(i % TERRAIN_W) - x_m);
    }
    float west_m = w->terrain.height[0], east_m = w->terrain.height[TERRAIN_W - 1];
    w->terrain.min_height_m = fminf(west_m, east_m);
    w->terrain.max_height_m = fmaxf(west_m, east_m);
}
#endif
