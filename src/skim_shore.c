#include "skim_shore.h"

#include "hash.h"

#define NET_M 0.7f
#define SALT 0x5714u
#define LOOK_AGAIN_M 2.0f
#define PER_PLACE 0.55f /* of the places of the net at the water's edge */
/* they lie from a little under the water's level to so far above it */
#define EDGE_LOW_M (-0.02f)
#define EDGE_HIGH_M 0.32f
#define FLAT_SHARE 0.35f

static bool stone_at(MappedLand land, uint32_t seed, int32_t col, int32_t row, LooseStone *out);
static bool is_taken(const LooseStones *shore, int32_t col, int32_t row);

void shore_look_round(LooseStones *shore, MappedLand land, uint32_t seed, Vec2 her_m) {
    if (!land.biomes->biome ||
        (shore->is_known && vec2_len(vec2_sub(her_m, shore->around_m)) < LOOK_AGAIN_M)) {
        return;
    }
    shore->is_known = true;
    shore->around_m = her_m;
    shore->count = 0;
    const int32_t reach = (int32_t)(SHORE_REACH_M / NET_M);
    const int32_t col = floor_to_i32(her_m.x / NET_M), row = floor_to_i32(her_m.y / NET_M);
    for (int32_t y = row - reach; y <= row + reach; y++) {
        for (int32_t x = col - reach; x <= col + reach && shore->count < SHORE_STONES; x++) {
            if (!is_taken(shore, x, y) && stone_at(land, seed, x, y, &shore->near[shore->count])) {
                shore->count++;
            }
        }
    }
}

int32_t shore_nearest(const LooseStones *shore, Vec2 at_m, float reach_m) {
    int32_t nearest = -1;
    for (int32_t i = 0; i < shore->count; i++) {
        const Vec3 at = shore->near[i].at;
        const float far_m = vec2_len(vec2_sub((Vec2){ at.x, at.y }, at_m));
        if (far_m < reach_m) {
            reach_m = far_m;
            nearest = i;
        }
    }
    return nearest;
}

void shore_take(LooseStones *shore, int32_t nth) {
    int32_t *taken = shore->taken[shore->taken_count++ % SHORE_TAKEN];
    taken[0] = shore->near[nth].col;
    taken[1] = shore->near[nth].row;
    shore->near[nth] = shore->near[--shore->count];
}

static bool is_taken(const LooseStones *shore, int32_t col, int32_t row) {
    for (int32_t i = 0; i < SHORE_TAKEN && i < shore->taken_count; i++) {
        if (shore->taken[i][0] == col && shore->taken[i][1] == row) {
            return true;
        }
    }
    return false;
}

static bool stone_at(MappedLand land, uint32_t seed, int32_t col, int32_t row, LooseStone *out) {
    const uint32_t own = hash2_u32(col, row, seed ^ SALT);
    if (unit_from_u32(own) > PER_PLACE) {
        return false;
    }
    const float right = unit_from_u32(hash_u32(own ^ 1u)), up = unit_from_u32(hash_u32(own ^ 2u));
    const Vec2 at = { ((float)col + right) * NET_M, ((float)row + up) * NET_M };
    const Terrain *t = land.terrain;
    if (at.x < 1 || at.y < 1 || at.x > t->last_x_m - 1 || at.y > t->last_y_m - 1) {
        return false;
    }
    const float ground_m = terrain_height(t, at.x, at.y);
    const float over_m = ground_m - biomes_water_level_m(land.biomes, t, at);
    if (over_m < EDGE_LOW_M || over_m > EDGE_HIGH_M) {
        return false;
    }
    const float size = unit_from_u32(hash_u32(own ^ 3u));
    const float kind = unit_from_u32(hash_u32(own ^ 4u));
    const float radius_m = lerpf(0.030f, 0.056f, size);
    /* how thick against its breadth: the flat ones 0.15 to 0.24, the others up to a ball */
    const float thick = kind < FLAT_SHARE ? lerpf(0.15f, 0.24f, kind / FLAT_SHARE)
                                          : lerpf(0.40f, 0.95f, (kind - FLAT_SHARE) / 0.65f);
    *out = (LooseStone){ .shape = stone_shape(radius_m, 2 * radius_m * thick),
                         .turn_rad = TAU_F * unit_from_u32(hash_u32(own ^ 5u)),
                         .col = col,
                         .row = row };
    out->at = (Vec3){ at.x, at.y, ground_m + 0.4f * out->shape.thick_m }; /* sunk in a little */
    return true;
}
