#include "storm.h"

#include <math.h>

#include "fnv.h"
#include "physics_constants.h"

#define CLOUD_OVER_SEA_M 600.0f
#define CLOUD_ASIDE 0.30f /* so far beside its foot it comes out, at most, of that height */
#define CHANNEL_LEAST_M 1200.0f /* inside the cloud */
#define CHANNEL_MOST_M 3200.0f
/* seconds from one to the next */
#define FIRST_BOLT_S 8.0f
#define BOLT_LEAST_S 14.0f /* a few a minute, never more */
#define BOLT_MOST_S 34.0f
#define GLOW_LEAST_S 4.0f
#define GLOW_MOST_S 13.0f
#define NEAREST_M 90.0f /* from her; as many between 90 and 180 m as between 800 and 1600 */
#define FARTHEST_M 1600.0f
/* TASTE: a bolt that comes down looks for what is high within this distance; a thing so far from
 * its way has to be so much higher than one beneath it */
#define SEEKS_M 45.0f
#define HIGHER_PER_M 0.35f
#define LAND_STEP_M 15.0f
#define AIMED_BENDS 0.3f

static Strike *add_strike(Storm *storm, Vec2 at_m);
static void find_highest(Strike *strike, const StormAround *around, Vec2 near_m);
static Vec2 any_place(Storm *storm, Vec2 centre_m);

void storm_init(Storm *storm, uint32_t seed) {
    *storm = (Storm){ .bolt_in_s = FIRST_BOLT_S, .scorched_tree = STRIKE_NO_TREE };
    rng_seed(&storm->rng, seed);
}

void storm_step(Storm *storm, const StormAround *around, float dt_s) {
    for (int32_t i = 0; i < STRIKES_KEPT; i++) {
        storm->strikes[i].age_s += dt_s;
    }
    storm->scorched_s += dt_s;
    if (around->regime != REGIME_STORM || storm->waits_for_orders) {
        return;
    }
    storm->bolt_in_s -= dt_s;
    storm->glow_in_s -= dt_s;
    if (storm->bolt_in_s <= 0) {
        storm->bolt_in_s = rng_range(&storm->rng, BOLT_LEAST_S, BOLT_MOST_S);
        storm_strike(storm, around, any_place(storm, around->centre_m));
    } else if (storm->glow_in_s <= 0) {
        storm->glow_in_s = rng_range(&storm->rng, GLOW_LEAST_S, GLOW_MOST_S);
        storm_glow(storm, any_place(storm, around->centre_m));
    }
}

void storm_strike(Storm *storm, const StormAround *around, Vec2 near_m) {
    Strike *strike = add_strike(storm, near_m);
    find_highest(strike, around, near_m);
    if (strike->tree != STRIKE_NO_TREE) {
        storm->scorched_tree = strike->tree;
        storm->scorched_s = 0;
    }
}

void storm_strike_at(Storm *storm, Vec3 foot) {
    Strike *strike = add_strike(storm, (Vec2){ foot.x, foot.y });
    strike->foot = foot;
    strike->is_aimed = true;
    strike->bends = AIMED_BENDS;
}

void storm_glow(Storm *storm, Vec2 at_m) {
    add_strike(storm, at_m)->is_in_cloud = true;
}

void storm_glow_away(Storm *storm, Vec2 at_m, Vec2 way) {
    Strike *strike = add_strike(storm, at_m);
    const float long_m = vec3_len(vec3_sub(strike->cloud_end, strike->cloud));
    strike->is_in_cloud = true;
    strike->cloud_end =
        vec3_add(strike->cloud, (Vec3){ long_m * way.x, long_m * way.y, 0 });
}

const Strike *storm_last(const Storm *storm) {
    return storm->count > 0 ? &storm->strikes[(storm->count - 1) % STRIKES_KEPT] : NULL;
}

bool strike_is_heard(const Strike *strike, float far_m, float dt_s) {
    const float comes_s = far_m / SOUND_SPEED_MPS;
    return comes_s <= strike->age_s && comes_s > strike->age_s - dt_s;
}

uint32_t storm_hash(uint32_t hash, const Storm *storm) {
    const Strike *last = storm_last(storm);
    if (!last) {
        return hash;
    }
    const float state[] = { last->foot.x, last->foot.y, last->foot.z, last->age_s };
    hash = fnv1a_bytes(hash, &storm->rng.state, sizeof storm->rng.state);
    return fnv1a_bytes(hash, state, sizeof state);
}

/* its place in the clouds; its foot straight below, at the level of the sea */
static Strike *add_strike(Storm *storm, Vec2 at_m) {
    Rng *rng = &storm->rng;
    Strike *strike = &storm->strikes[storm->count++ % STRIKES_KEPT];
    const float aside_m = CLOUD_OVER_SEA_M * CLOUD_ASIDE * rng_unit(rng);
    const float turn = rng_range(rng, -PI_F, PI_F), goes = rng_range(rng, -PI_F, PI_F);
    const float long_m = rng_range(rng, CHANNEL_LEAST_M, CHANNEL_MOST_M);
    const Vec3 cloud = { at_m.x + aside_m * cosf(turn), at_m.y + aside_m * sinf(turn),
                         CLOUD_OVER_SEA_M };
    *strike = (Strike){ .cloud = cloud,
                        .foot = { at_m.x, at_m.y, 0 },
                        .cloud_end = vec3_add(cloud, (Vec3){ long_m * cosf(goes),
                                                             long_m * sinf(goes), 0 }),
                        .tree = STRIKE_NO_TREE,
                        .bends = 1,
                        .shape = rng_u32(rng) };
    return strike;
}

static Vec2 any_place(Storm *storm, Vec2 centre_m) {
    const float far_m =
        NEAREST_M * powf(FARTHEST_M / NEAREST_M, rng_unit(&storm->rng));
    const float turn = rng_range(&storm->rng, -PI_F, PI_F);
    return vec2_add(centre_m, (Vec2){ far_m * cosf(turn), far_m * sinf(turn) });
}

/* the ground on a net of LAND_STEP_M, and the tops of trees */
static void find_highest(Strike *strike, const StormAround *around, Vec2 near_m) {
    const Terrain *land = around->terrain;
    float best_m = -INFINITY;
    for (float y = -SEEKS_M; y <= SEEKS_M; y += LAND_STEP_M) {
        for (float x = -SEEKS_M; x <= SEEKS_M; x += LAND_STEP_M) {
            const Vec2 at = { near_m.x + x, near_m.y + y };
            const float top_m = fmaxf(terrain_height(land, at.x, at.y), land->sea_level_m);
            if (top_m - HIGHER_PER_M * hypotf(x, y) > best_m) {
                best_m = top_m - HIGHER_PER_M * hypotf(x, y);
                strike->foot = (Vec3){ at.x, at.y, top_m };
            }
        }
    }
    const TreeSquares near = trees_squares(around->trees, near_m, SEEKS_M);
    for (int32_t y = near.y0; y <= near.y1; y++) {
        const int32_t *first = &around->trees->first_in_square[y * around->trees->squares_x];
        for (int32_t i = first[near.x0]; near.x0 <= near.x1 && i < first[near.x1 + 1]; i++) {
            const Tree *tree = &around->trees->items[i];
            const float off_m = hypotf(tree->foot.x - near_m.x, tree->foot.y - near_m.y);
            const float top_m = tree->foot.z + tree->height_m;
            if (!tree->is_felled && off_m < SEEKS_M && top_m - HIGHER_PER_M * off_m > best_m) {
                best_m = top_m - HIGHER_PER_M * off_m;
                strike->foot = (Vec3){ tree->foot.x, tree->foot.y, top_m };
                strike->tree = i;
            }
        }
    }
}
