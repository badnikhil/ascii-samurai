#include "look_wet.h"

#include <string.h>

#include "look_scene.h"

#define GRASS_HIDES 20 /* units of water for each step of cover: thin grass hides a puddle too */
#define CUT_SHOWS (UINT8_MAX / 8) /* share cut off: mown to the eye, as in low_grass */
#define CANAL_HALF_M 20.0f        /* is_canal in common.glsl */
#define POND_UNDER_LAND_M 0.05f   /* WATER_M in common.glsl */

static float pond_level_m(const LookScene *look);
static LookWet wet_cell(uint32_t water, uint32_t cover);
static uint32_t cover_over(const Grass *grass, int32_t ix, int32_t iy);
static uint32_t cover_of(const Grass *grass, int32_t ix, int32_t iy);
static void round_off(LookWet *wet, int32_t stride);

void look_wet_collect(LookScene *look, const Puddles *puddles, const Grass *grass) {
    const Vec4 pond = look->set.pond;
    const Vec2 her = { look->her.x, look->her.y };
    look->mirror_m = pond.z > 0       ? pond_level_m(look)
                     : look->has_fresh ? look->fresh_m
                                       : terrain_height(look->terrain, her.x, her.y);
    look->is_wet = look->has_puddles = false;
    memset(look->wet, 0, LOOK_NEAR_CELLS * sizeof *look->wet);
    const GroundRect awake = look->grass.awake, rect = ground_clip(puddles->grid, awake);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const uint32_t water = puddles->water[ground_index(puddles->grid, ix, iy)];
            if (water > 0) {
                look->wet[ix - awake.ix0 + (iy - awake.iy0) * GROUND_ACTIVE_COLS] =
                    wet_cell(water, water > PUDDLES_SKIN ? cover_over(grass, ix, iy) : 0);
                look->is_wet = true;
            }
        }
    }
    for (int32_t i = 0; look->is_wet && i < LOOK_NEAR_CELLS; i++) {
        look->has_puddles |= look->wet[i].depth > 255 * PUDDLES_DEEP_MM / LOOK_WATER_MM;
    }
    for (int32_t i = 0; look->is_wet && i < 2; i++) {
        round_off(look->wet, 1);
        round_off(look->wet, GROUND_ACTIVE_COLS);
    }
    look->has_mirror = pond.z > 0 || look->has_puddles || look->has_fresh;
}

Canal look_canal(const LookScene *look) {
    const Vec4 pond = look->set.pond;
    return (Canal){ pond.z > CANAL_HALF_M,
                    { look->set.at.x + pond.x, look->set.at.y + pond.y },
                    { pond.z, pond.w },
                    pond.z > 0 ? pond_level_m(look) : 0 };
}

static float pond_level_m(const LookScene *look) {
    const LookSet *set = &look->set;
    return terrain_height(look->terrain, set->at.x + set->pond.x, set->at.y + set->pond.y) -
           POND_UNDER_LAND_M;
}

static LookWet wet_cell(uint32_t water, uint32_t cover) {
    const uint32_t hidden = PUDDLES_SKIN + cover * GRASS_HIDES;
    const uint32_t on = water > hidden ? water - hidden : 0;
    const uint32_t depth = on * 255 / (LOOK_WATER_MM * (uint32_t)PUDDLES_UNITS_PER_MM);
    const uint32_t wetness = water * 255 / PUDDLES_SKIN;
    return (LookWet){ (uint8_t)(wetness < 255 ? wetness : 255),
                      (uint8_t)(depth < 255 ? depth : 255) };
}

/* The grass over a cell (of the world); mown grass hides nothing. A gap of one metre, as sowing
 * leaves them, is hidden by the blades on both sides of it. */
static uint32_t cover_over(const Grass *grass, int32_t ix, int32_t iy) {
    const GroundGrid *grid = grass->grid;
    const uint32_t own = cover_of(grass, ix, iy);
    const int32_t col = ix - grid->origin_ix, row = iy - grid->origin_iy;
    if (own > 0 || col < LOOK_CELLS_PER_M || row < LOOK_CELLS_PER_M ||
        col >= grid->cols - LOOK_CELLS_PER_M || row >= grid->rows - LOOK_CELLS_PER_M) {
        return own;
    }
    const uint32_t west = cover_of(grass, ix - LOOK_CELLS_PER_M, iy);
    const uint32_t east = cover_of(grass, ix + LOOK_CELLS_PER_M, iy);
    const uint32_t south = cover_of(grass, ix, iy - LOOK_CELLS_PER_M);
    const uint32_t north = cover_of(grass, ix, iy + LOOK_CELLS_PER_M);
    const uint32_t across = west < east ? west : east, along = south < north ? south : north;
    return across > along ? across : along;
}

static uint32_t cover_of(const Grass *grass, int32_t ix, int32_t iy) {
    const int32_t cell = ground_index(grass->grid, ix, iy);
    return look_grass_share_cut(grass, cell) > CUT_SHOWS ? 0 : grass->cover[cell];
}

/* A quarter of each neighbour along the stride, so that a shore has no corners where the cells
 * have. It runs over the seam from row to row: there is nothing to see so far out. */
static void round_off(LookWet *wet, int32_t stride) {
    enum { BYTES = LOOK_NEAR_CELLS * sizeof(LookWet) };
    uint8_t was[BYTES], *restrict out = (uint8_t *)wet;
    const int32_t step = stride * (int32_t)sizeof *wet;
    memcpy(was, wet, BYTES);
    for (int32_t i = step; i < BYTES - step; i++) {
        out[i] = (uint8_t)((was[i - step] + 2 * was[i] + was[i + step]) >> 2);
    }
}
