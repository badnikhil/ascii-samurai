#include "rain_map.h"

#include <math.h>
#include <stdlib.h>

#include "roof_fire.h"

#define COLLIDERS_NEAR_MAX 512

typedef struct {
    int32_t ix0, iy0, ix1, iy1; /* cells of the world, the last ones not included */
} CellRange;

static void map_cells(Rain *rain, const RainAround *around, CellRange cells);
static void map_collider(Rain *rain, const Shape *shape, CellRange cells);
static void map_cover(Rain *rain, const RainCover *cover, CellRange cells);
static void map_roofs(Rain *rain, const RainAround *around, CellRange cells);
static CellRange cells_under(Vec2 at, Vec2 half_m, CellRange within);

void rain_map_follow(Rain *rain, const RainAround *around) {
    const int32_t ix = floor_to_i32(around->centre_m.x / RAIN_CELL_M) - RAIN_CELLS / 2;
    const int32_t iy = floor_to_i32(around->centre_m.y / RAIN_CELL_M) - RAIN_CELLS / 2;
    const int32_t east = ix - rain->first_ix, north = iy - rain->first_iy;
    const bool is_far = abs(east) >= RAIN_CELLS || abs(north) >= RAIN_CELLS;
    rain->is_new |= is_far && rain->has_map && rain->count > 0; /* she was put elsewhere */
    const CellRange all = { ix, iy, ix + RAIN_CELLS, iy + RAIN_CELLS };
    rain->base_m = terrain_height(around->terrain, around->centre_m.x, around->centre_m.y);
    rain->first_ix = ix;
    rain->first_iy = iy;
    const int32_t open = around->roofs ? roof_fires_open(around->roofs) : 0;
    if (is_far || !rain->has_map || rain->collider_changes != around->colliders->changes ||
        rain->roofs_open != open) {
        rain->has_map = true;
        rain->roofs_open = open;
        rain->collider_changes = around->colliders->changes;
        map_cells(rain, around, all);
        return;
    }
    if (east != 0) {
        const int32_t ix0 = east > 0 ? all.ix1 - east : ix;
        map_cells(rain, around, (CellRange){ ix0, iy, ix0 + abs(east), all.iy1 });
    }
    if (north != 0) {
        const int32_t iy0 = north > 0 ? all.iy1 - north : iy;
        map_cells(rain, around, (CellRange){ ix, iy0, all.ix1, iy0 + abs(north) });
    }
}

static void map_cells(Rain *rain, const RainAround *around, CellRange cells) {
    const float sea_m = around->terrain->sea_level_m;
    for (int32_t iy = cells.iy0; iy < cells.iy1; iy++) {
        for (int32_t ix = cells.ix0; ix < cells.ix1; ix++) {
            const Vec2 at = rain_map_middle(ix, iy);
            const float ground_m = terrain_height(around->terrain, at.x, at.y);
            const int32_t cell = rain_map_index(ix, iy);
            rain->floor_m[cell] = fmaxf(ground_m, sea_m);
            rain->floor_surface[cell] = sea_m > ground_m ? RAIN_ON_WATER : RAIN_ON_GROUND;
            rain->cover_m[cell] = rain->cover_under_m[cell] = RAIN_NOTHING_M;
        }
    }
    ColliderId near[COLLIDERS_NEAR_MAX];
    const Vec2 low = rain_map_middle(cells.ix0, cells.iy0),
               high = rain_map_middle(cells.ix1, cells.iy1);
    const int32_t count =
        colliders_query_circle(around->colliders, vec2_lerp(low, high, 0.5f),
                               0.5f * vec2_len(vec2_sub(high, low)), near, COLLIDERS_NEAR_MAX);
    for (int32_t i = 0; i < count; i++) {
        map_collider(rain, &colliders_get(around->colliders, near[i])->shape, cells);
    }
    for (int32_t i = 0; i < rain->cover_count; i++) {
        map_cover(rain, &rain->covers[i], cells);
    }
    if (around->roofs) {
        map_roofs(rain, around, cells);
    }
    for (int32_t iy = cells.iy0; iy < cells.iy1; iy++) {
        for (int32_t ix = cells.ix0; ix < cells.ix1; ix++) {
            const int32_t cell = rain_map_index(ix, iy);
            rain->highest_m[cell] = fmaxf(rain->floor_m[cell], rain->cover_m[cell]);
        }
    }
}

static void map_collider(Rain *rain, const Shape *shape, CellRange cells) {
    const float r = shape->radius_m;
    const CellRange under =
        cells_under(shape->at, (Vec2){ shape->half_m.x + r, shape->half_m.y + r }, cells);
    for (int32_t iy = under.iy0; iy < under.iy1; iy++) {
        for (int32_t ix = under.ix0; ix < under.ix1; ix++) {
            const Vec2 at = rain_map_middle(ix, iy);
            const float inside_m = -shape_footprint_gap(shape, at).gap_m;
            const int32_t cell = rain_map_index(ix, iy);
            if (inside_m < 0) {
                continue;
            }
            const float away_m = r - inside_m;
            const float top_m =
                shape->z1 + (shape->round_ends ? sqrtf(fmaxf(r * r - away_m * away_m, 0)) : 0);
            if (top_m > rain->floor_m[cell]) {
                rain->floor_m[cell] = top_m;
                rain->floor_surface[cell] = RAIN_ON_SOLID;
            }
        }
    }
}

static void map_cover(Rain *rain, const RainCover *cover, CellRange cells) {
    const CellRange under = cells_under(cover->at, cover->half_m, cells);
    for (int32_t iy = under.iy0; iy < under.iy1; iy++) {
        for (int32_t ix = under.ix0; ix < under.ix1; ix++) {
            const Vec2 off = vec2_sub(rain_map_middle(ix, iy), cover->at);
            const Vec2 part = { off.x / cover->half_m.x, off.y / cover->half_m.y };
            const float top_m = cover->top_m + vec2_dot(off, cover->rise);
            const int32_t cell = rain_map_index(ix, iy);
            if (top_m > rain->cover_m[cell] && !(cover->is_round && vec2_len(part) > 1)) {
                rain->cover_m[cell] = top_m;
                rain->cover_under_m[cell] = top_m - cover->thick_m;
                rain->cover_id[cell] = (uint8_t)(cover - rain->covers);
            }
        }
    }
}

/* of thatch or tiles, whole or with holes that fire has made */
static void map_roofs(Rain *rain, const RainAround *around, CellRange cells) {
    for (int32_t i = 0; i < around->village->house_count; i++) {
        const House *house = &around->village->houses[i];
        const float reach_m = vec2_len(house->walls.half_m) + 1.5f * house->eave_out_m;
        const CellRange under =
            cells_under(house->walls.at_m, (Vec2){ reach_m, reach_m }, cells);
        for (int32_t iy = under.iy0; iy < under.iy1; iy++) {
            for (int32_t ix = under.ix0; ix < under.ix1; ix++) {
                const Vec2 at = rain_map_middle(ix, iy);
                const float top_m = house_roof_m(house, at);
                const int32_t cell = rain_map_index(ix, iy);
                if (top_m > rain->cover_m[cell] && !roof_fires_is_open(around->roofs, at)) {
                    rain->cover_m[cell] = top_m;
                    rain->cover_under_m[cell] = top_m - house->roof_thick_m;
                    rain->cover_id[cell] = RAIN_COVERS_MAX;
                }
            }
        }
    }
}

/* those with their middle in the rectangle */
static CellRange cells_under(Vec2 at, Vec2 half_m, CellRange within) {
    const int32_t ix0 = floor_to_i32((at.x - half_m.x) / RAIN_CELL_M + 0.5f);
    const int32_t iy0 = floor_to_i32((at.y - half_m.y) / RAIN_CELL_M + 0.5f);
    const int32_t ix1 = floor_to_i32((at.x + half_m.x) / RAIN_CELL_M + 0.5f);
    const int32_t iy1 = floor_to_i32((at.y + half_m.y) / RAIN_CELL_M + 0.5f);
    return (CellRange){ ix0 > within.ix0 ? ix0 : within.ix0, iy0 > within.iy0 ? iy0 : within.iy0,
                        ix1 < within.ix1 ? ix1 : within.ix1, iy1 < within.iy1 ? iy1 : within.iy1 };
}

Vec2 rain_map_middle(int32_t ix, int32_t iy) {
    return (Vec2){ ((float)ix + 0.5f) * RAIN_CELL_M, ((float)iy + 0.5f) * RAIN_CELL_M };
}
