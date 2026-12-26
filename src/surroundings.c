#include "surroundings.h"

#include "river_sound.h"

#define AGAIN_A_STEP 2 /* the whole map in 5 s */
#define OVERHEAD_M 2.0f
#define WIDE_M 1.0f /* half of a roof at least */
#define NEAREST_THING_M 0.5f
#define THINGS_MAX 8

static AroundKind kind_at(const Sim *sim, PavedAt paved_at, int32_t x_m, int32_t y_m);
static bool is_overhead(const Sim *sim, Vec3 at, AroundKind *out_kind);

void surroundings_follow(Surroundings *around, const Sim *sim, PavedAt paved_at, Vec2 at_m) {
    /* never below 0, so that the modulo of a square is the same everywhere */
    const int32_t west_m = (int32_t)fmaxf(at_m.x - SURROUNDINGS_SIDE / 2, 0);
    const int32_t south_m = (int32_t)fmaxf(at_m.y - SURROUNDINGS_SIDE / 2, 0);
    for (int32_t y_m = south_m; y_m < south_m + SURROUNDINGS_SIDE; y_m++) {
        const bool has_row =
            around->is_known && y_m >= around->south_m && y_m < around->south_m + SURROUNDINGS_SIDE;
        for (int32_t x_m = west_m; x_m < west_m + SURROUNDINGS_SIDE; x_m++) {
            if (!has_row || x_m < around->west_m || x_m >= around->west_m + SURROUNDINGS_SIDE) {
                around->kind[y_m % SURROUNDINGS_SIDE][x_m % SURROUNDINGS_SIDE] =
                    (uint8_t)kind_at(sim, paved_at, x_m, y_m);
            }
        }
    }
    around->is_known = true;
    around->west_m = west_m;
    around->south_m = south_m;
    for (int32_t i = 0; i < AGAIN_A_STEP; i++) {
        const int32_t x_m = west_m + around->next_again % SURROUNDINGS_SIDE;
        const int32_t y_m = south_m + around->next_again / SURROUNDINGS_SIDE;
        around->kind[y_m % SURROUNDINGS_SIDE][x_m % SURROUNDINGS_SIDE] =
            (uint8_t)kind_at(sim, paved_at, x_m, y_m);
        around->next_again = (around->next_again + 1) % (SURROUNDINGS_SIDE * SURROUNDINGS_SIDE);
    }
}

static AroundKind kind_at(const Sim *sim, PavedAt paved_at, int32_t x_m, int32_t y_m) {
    static const AroundKind KIND_OF[FOOTING_KINDS] = {
        [FOOTING_SOIL] = AROUND_SOIL,     [FOOTING_SAND] = AROUND_SOIL,
        [FOOTING_WET_SAND] = AROUND_SOIL, [FOOTING_STONE] = AROUND_STONE,
        [FOOTING_PEBBLES] = AROUND_STONE, [FOOTING_WOOD] = AROUND_ROOF,
        [FOOTING_WATER] = AROUND_POND,    [FOOTING_SNOW] = AROUND_SOIL,
    };
    Vec3 at = { (float)x_m + 0.5f, (float)y_m + 0.5f, 0 };
    at.z = terrain_height(&sim->terrain, at.x, at.y);
    AroundKind kind;
    if (is_overhead(sim, at, &kind)) {
        return kind;
    }
    if (at.z < sim->terrain.sea_level_m) {
        return AROUND_SEA;
    }
    const Footing footing = footing_of_ground(sim, paved_at, at);
    if (footing.kind == FOOTING_WATER && river_runs_at(sim, (Vec2){ at.x, at.y })) {
        return AROUND_SEA; /* rain sounds alike on both */
    }
    return footing.grass_m > 0 ? AROUND_GRASS : KIND_OF[footing.kind];
}

static bool is_overhead(const Sim *sim, Vec3 at, AroundKind *out_kind) {
    ColliderId near[THINGS_MAX];
    const int32_t count = colliders_query_circle(&sim->colliders, (Vec2){ at.x, at.y },
                                                 NEAREST_THING_M, near, THINGS_MAX);
    for (int32_t i = 0; i < count; i++) {
        const Shape *shape = &colliders_get(&sim->colliders, near[i])->shape;
        if (shape->z1 > at.z + OVERHEAD_M) {
            const float half_m = shape->radius_m + fminf(shape->half_m.x, shape->half_m.y);
            *out_kind = half_m >= WIDE_M ? AROUND_ROOF : AROUND_TREE;
            return true;
        }
    }
    return false;
}
