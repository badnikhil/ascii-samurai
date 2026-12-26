#include <math.h>

#include "footing.h"
#include "leaves_parts.h"

#define LOOKS_CLOSER_M 1.5f
#define THICK_M 0.008f       /* over what it lies on: half of a dry, curled leaf */
#define LANDS_ON_M 2.2f      /* on solid things no higher than this; a pole is no place to lie */
#define WET_FROM_M 0.03f     /* as footing.c: deep enough to be water */
#define GRASS_HOLDS_M 0.35f  /* from longer grass than this it sinks in no deeper */
#define WALL_M 0.25f         /* so much higher than the leaf keeps the wind off */
#define LEE_M 1.0f           /* and so far behind it */
#define HOLLOW_REACH_M 1.2f
#define HOLLOW_M 0.10f

static bool is_on_map(const Rain *map, Vec2 at);
static float water_m(const Sim *sim, Vec2 at, float ground_m);

/* A copy of what the simulation's rain keeps, made by the same code: that one stands still in dry
 * weather, and its state must not follow from a picture. */
void leaf_tops_follow(struct LeafTops *tops, const Sim *sim, Vec2 her) {
    Rain *map = &tops->map;
    if (map->cover_count != sim->rain.cover_count) {
        map->cover_count = sim->rain.cover_count;
        for (int32_t i = 0; i < map->cover_count; i++) {
            map->covers[i] = sim->rain.covers[i];
        }
        map->has_map = false;
    }
    const RainAround around = { .terrain = &sim->terrain, .colliders = &sim->colliders,
                                .centre_m = her };
    rain_map_follow(map, &around);
}

LeafRest leaf_rest_under(const struct LeafTops *tops, const Sim *sim, Vec3 at, uint32_t own) {
    const Rain *map = &tops->map;
    const Vec2 here = { at.x, at.y };
    const TerrainSample land = terrain_sample(&sim->terrain, at.x, at.y);
    const float ground_m = (float)land.height_m;
    if (is_on_map(map, here)) {
        const int32_t cell = rain_map_at(at.x, at.y);
        const RainCover *cover = &map->covers[map->cover_id[cell]];
        if (map->cover_m[cell] > RAIN_NOTHING_M && at.z > map->cover_under_m[cell] &&
            cover->surface != RAIN_ON_LEAVES) {
            const Vec2 off = vec2_sub(here, cover->at);
            return (LeafRest){ cover->top_m + vec2_dot(off, cover->rise) + THICK_M,
                               vec3_norm((Vec3){ -cover->rise.x, -cover->rise.y, 1 }),
                               UNDER_SOLID };
        }
        const float floor_m = map->floor_m[cell];
        if (map->floor_surface[cell] == RAIN_ON_SOLID && floor_m - ground_m < LANDS_ON_M &&
            at.z > floor_m - WALL_M) {
            return (LeafRest){ floor_m + THICK_M, { 0, 0, 1 }, UNDER_SOLID };
        }
    }
    if (at.z - ground_m > LOOKS_CLOSER_M) { /* PERF: what it is made of matters only close by */
        return (LeafRest){ ground_m, { 0, 0, 1 }, UNDER_GROUND };
    }
    const float level_m = water_m(sim, here, ground_m);
    if (level_m > ground_m) {
        return (LeafRest){ level_m + 0.5f * THICK_M, { 0, 0, 1 }, UNDER_WATER };
    }
    /* the blades hold it up, each leaf at another height */
    const float grass_m =
        fminf(footing_of_ground(sim, NULL, (Vec3){ at.x, at.y, ground_m }).grass_m, GRASS_HOLDS_M);
    const float held_m = grass_m * lerpf(0.35f, 0.95f, unit_from_u32(hash_u32(own ^ 0x9a55u)));
    return (LeafRest){ ground_m + THICK_M + held_m, terrain_normal(&sim->terrain, at.x, at.y),
                       UNDER_GROUND };
}

bool leaf_is_wall(const struct LeafTops *tops, const Sim *sim, Vec2 at, float z_m) {
    if (!is_on_map(&tops->map, at)) {
        return false;
    }
    const int32_t cell = rain_map_at(at.x, at.y);
    const float top_m = tops->map.floor_m[cell];
    return tops->map.floor_surface[cell] == RAIN_ON_SOLID && top_m > z_m + WALL_M &&
           terrain_height(&sim->terrain, at.x, at.y) < top_m;
}

bool leaf_is_sheltered(const struct LeafTops *tops, const Sim *sim, Vec3 at, Vec2 wind_mps) {
    const Vec2 way = vec2_norm(wind_mps), here = { at.x, at.y };
    static const float LOOKS_M[] = { -LEE_M, -0.6f * LEE_M, -0.3f * LEE_M, 0.25f };
    for (size_t i = 0; i < sizeof LOOKS_M / sizeof LOOKS_M[0]; i++) {
        if (leaf_is_wall(tops, sim, vec2_add(here, vec2_scale(way, LOOKS_M[i])), at.z)) {
            return true;
        }
    }
    const Vec2 out = vec2_scale(way, HOLLOW_REACH_M);
    const float before = terrain_height(&sim->terrain, at.x - out.x, at.y - out.y);
    const float behind = terrain_height(&sim->terrain, at.x + out.x, at.y + out.y);
    return 0.5f * (before + behind) - terrain_height(&sim->terrain, at.x, at.y) > HOLLOW_M;
}

static bool is_on_map(const Rain *map, Vec2 at) {
    const int32_t ix = floor_to_i32(at.x * (1 / RAIN_CELL_M)) - map->first_ix;
    const int32_t iy = floor_to_i32(at.y * (1 / RAIN_CELL_M)) - map->first_iy;
    return map->has_map && ix >= 0 && ix < RAIN_CELLS && iy >= 0 && iy < RAIN_CELLS;
}

/* the level of the water there, -INFINITY on dry land. feature/sparks has the same as
 * sparks_water_m: when both are joined, one of them goes */
static float water_m(const Sim *sim, Vec2 at, float ground_m) {
    const KoiPond *pond = &sim->koi.pond;
    if (pond->half_m.x > 0 && koi_shore(pond, at) < 1) {
        return fmaxf(pond->surface_m, ground_m + 1e-3f); /* the ground there knows no pond */
    }
    const float level_m = sim->biomes.biome ? biomes_water_level_m(&sim->biomes, &sim->terrain, at)
                                            : sim->terrain.sea_level_m;
    return level_m > ground_m + WET_FROM_M ? level_m : -INFINITY;
}
