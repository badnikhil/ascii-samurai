#include "footing.h"

#include "ground_material.h"

#define ON_TERRAIN_M 0.01f /* higher above it than this she stands on something */
#define UNDER_FOOT_M 0.25f /* so near her middle is what she stands on */
#define UNDER_FOOT_MAX 8
/* the views blend the water that runs through a post over its neighbours: this is left of it */
#define STREAM_BLEND 0.4f
#define SNOW_FROM_M 0.012f /* less does not cover the ground */
#define WET_FROM_M 0.03f /* deep enough to splash */

static bool stands_on_a_thing(const Sim *sim, FootingKind *out_kind);
static FootingKind kind_of_ground(MappedLand land, Vec3 sole);
static float grass_at(const Grass *grass, Vec3 sole);

Footing footing_of_hero(const Sim *sim, PavedAt paved_at, Vec3 sole) {
    Footing footing = { 0 };
    return stands_on_a_thing(sim, &footing.kind) ? footing : footing_of_ground(sim, paved_at, sole);
}

bool footing_is_wet(const Sim *sim, Vec2 at_m) {
    const MappedLand land = sim_land(sim);
    return land.biomes->biome && biomes_water_level_m(land.biomes, land.terrain, at_m) >
                                     terrain_height(land.terrain, at_m.x, at_m.y) + WET_FROM_M;
}

Footing footing_of_ground(const Sim *sim, PavedAt paved_at, Vec3 at) {
    Footing footing = { 0 };
    if (!paved_at || !paved_at((Vec2){ at.x, at.y }, &footing.kind)) {
        const bool is_wet = footing_is_wet(sim, (Vec2){ at.x, at.y });
        footing.kind = is_wet ? FOOTING_WATER : kind_of_ground(sim_land(sim), at);
        footing.grass_m = footing.kind == FOOTING_WATER ? 0 : grass_at(&sim->grass, at);
    }
    if (footing.kind != FOOTING_WATER &&
        snow_depth_m(&sim->snow, &sim->terrain, (Vec2){ at.x, at.y }) > SNOW_FROM_M) {
        footing = (Footing){ .kind = FOOTING_SNOW };
    }
    return footing;
}

/* The gait puts her feet on the terrain, so it is her middle that tells. */
static bool stands_on_a_thing(const Sim *sim, FootingKind *out_kind) {
    const Vec3 at = sim->world.ents[sim->hero_entity].pos;
    if (at.z <= terrain_height(&sim->terrain, at.x, at.y) + ON_TERRAIN_M) {
        return false;
    }
    if (sim->bridge_walk.is_on) {
        *out_kind = FOOTING_WOOD;
        return true;
    }
    ColliderId near[UNDER_FOOT_MAX];
    const int32_t count = colliders_query_circle(&sim->colliders, (Vec2){ at.x, at.y },
                                                 UNDER_FOOT_M, near, UNDER_FOOT_MAX);
    for (int32_t i = 0; i < count; i++) {
        const Collider *thing = colliders_get(&sim->colliders, near[i]);
        const float top_m = thing->shape.z1 + (thing->shape.round_ends ? thing->shape.radius_m : 0);
        if (fabsf(top_m - at.z) < ON_TERRAIN_M) {
            *out_kind = footing_of_surface(&thing->surface);
            return true;
        }
    }
    return false;
}

/* A surface has numbers and no name: only wood can be cut, and only stone throws back so much. */
FootingKind footing_of_surface(const SurfaceProps *surface) {
    if (surface->cut_j_per_m2 > 0) {
        return FOOTING_WOOD;
    }
    return surface->restitution >= SURFACE_STONE.restitution ? FOOTING_STONE : FOOTING_SOIL;
}

static FootingKind kind_of_ground(MappedLand land, Vec3 sole) {
    static const FootingKind KIND_OF[GROUND_MATERIALS] = {
        [GROUND_EARTH] = FOOTING_SOIL,        [GROUND_SAND] = FOOTING_SAND,
        [GROUND_WET_SAND] = FOOTING_WET_SAND, [GROUND_ROCK] = FOOTING_STONE,
        [GROUND_PEBBLES] = FOOTING_PEBBLES,   [GROUND_LITTER] = FOOTING_SOIL,
        [GROUND_SHEATHS] = FOOTING_SOIL,      [GROUND_MUD] = FOOTING_SOIL,
        [GROUND_TRODDEN] = FOOTING_SOIL,
    };
    const Terrain *terrain = land.terrain;
    const TerrainSample ground = terrain_sample(terrain, sole.x, sole.y);
    const GroundPlace place = {
        .above_sea_m = (float)ground.height_m - terrain->sea_level_m,
        .slope = vec2_len((Vec2){ ground.slope_x, ground.slope_y }),
        .stream_root_m = STREAM_BLEND * sqrtf(terrain_catchment_m2(terrain, sole.x, sole.y)),
        .soil = BIOME_GROUND[biomes_at(land.biomes, sole.x, sole.y)],
    };
    return place.above_sea_m < 0 ? FOOTING_WATER : KIND_OF[ground_material_at(place)];
}

static float grass_at(const Grass *grass, Vec3 sole) {
    const GroundCell cell = ground_cell_of((Vec2){ sole.x, sole.y });
    if (!grass->is_sown || !ground_contains(grass->grid, cell.ix, cell.iy)) {
        return 0;
    }
    const int32_t i = ground_index(grass->grid, cell.ix, cell.iy);
    return (float)grass->length_cm[i] * GRASS_M_PER_CM * (float)grass->cover[i] / UINT8_MAX;
}
