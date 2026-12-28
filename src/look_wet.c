#include "look_wet.h"

#include <string.h>

#include "look_scene.h"

#define GRASS_HIDES 20 /* units of water for each step of cover: thin grass hides a puddle too */
#define CUT_SHOWS (UINT8_MAX / 8) /* share cut off: mown to the eye, as in low_grass */
#define CANAL_HALF_M 20.0f        /* is_canal in common.glsl */
#define POND_UNDER_LAND_M 0.05f   /* WATER_M in common.glsl */

static float pond_level_m(const LookScene *look);
static LookWet wet_cell(uint32_t water, uint32_t cover);
static uint32_t grown_back(const Grass *grass, int32_t cell);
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

void look_wet_add_burnt(LookScene *look, const GrassFire *fire, const Grass *grass) {
    enum { SIDE = GRASS_FIRE_GROUND_CELLS };
    const GroundRect awake = look->grass.awake, scar = fire->scar;
    const GroundRect rect = ground_rect_intersect(
        ground_clip(grass->grid, awake),
        (GroundRect){ scar.ix0 * SIDE, scar.iy0 * SIDE, scar.ix1 * SIDE, scar.iy1 * SIDE });
    look->is_burnt = rect.ix0 < rect.ix1 && rect.iy0 < rect.iy1;
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const GroundCell cell = { ix / SIDE, iy / SIDE };
            const int32_t tuft = ground_index(grass->grid, ix, iy);
            const uint32_t black = fire->burnt[cell.iy * fire->burnt_cols + cell.ix];
            const GrassFireCell *now = grass_fire_at(fire, cell);
            if (black == 0) {
                continue;
            }
            LookWet *there =
                &look->wet[ix - awake.ix0 + (iy - awake.iy0) * GROUND_ACTIVE_COLS];
            /* blades that are half gone are as black as any, not half golden */
            const uint32_t gone = 2 * (UINT8_MAX - grown_back(grass, tuft));
            there->burnt = (uint8_t)(gone < UINT8_MAX ? black * gone / UINT8_MAX : black);
            there->glows = now ? (uint8_t)(UINT8_MAX * now->glows) : 0;
        }
    }
}

/* 255: the grass is as high as it gets; 0 where none ever grew */
static uint32_t grown_back(const Grass *grass, int32_t cell) {
    return grass->cover[cell] > 0 ? UINT8_MAX - (uint32_t)look_grass_share_cut(grass, cell) : 0;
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
    return (LookWet){ .wetness = (uint8_t)(wetness < 255 ? wetness : 255),
                      .depth = (uint8_t)(depth < 255 ? depth : 255) };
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
