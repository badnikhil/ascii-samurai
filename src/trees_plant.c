/* where the trees of an island stand, and which */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"
#include "noise.h"
#include "orbit.h"
#include "trees.h"

#define SPOT_M 2.0f     /* at most one trunk in a square of this size */
#define APART_M 1.9f    /* from trunk to trunk, or she cannot pass */
#define KEEP_OFF_M 1.6f /* from paths, water and rock */
#define SHORE_M 1.8f    /* above the sea: salt and sand below that */
#define STEEP 0.55f
#define SHRINE_CLEAR_M 9.0f
#define POND_SIGHT_M 34.0f /* so far before the middle of the pond nothing hides its shore */
#define VILLAGE_TREES_PER_M2 0.008f /* people have planted them there */
#define HOUSE_CLEAR_M 1.6f /* from eaves, fences and whatever else the village has */
/* where one looks at the waterfall: round its edge, along its stream, and before its pool */
#define FALL_CLEAR_M 16.0f
#define FALL_STREAM_CLEAR_M 7.0f
#define FALL_SIGHT_M 25.0f
#define FALL_SIGHT_HALF_M 9.0f
/* By the paths, between them and the camera, stands a tree now and then whose top comes into the
 * lower edge of the picture: something dark and near, before which the rest lies far. */
#define NEAR_EYE_EVERY_M 16.0f
#define NEAR_EYE_SHARE 0.85f
#define NEAR_EYE_SHOWS_RAD 0.075f /* so far over the lower edge; half the picture is 0.159 */
#define NEAR_EYE_ASIDE_M 7.0f
/* a forest: thick stands and glades */
#define STAND_M 17.0f
#define STAND_LOW 0.40f /* the noise that gives a glade, and the thickest stand */
#define STAND_HIGH 0.58f
#define GLADE_SHARE 0.25f
#define STAND_SHARE 1.62f
/* and its edge */
#define EDGE_M 9.0f              /* as deep as this the forest is loose */
#define EDGE_SHARE 0.55f         /* of the trees of the inside */
#define OUTSIDE_SHARE 0.16f      /* so many of them have gone out into the meadow, near it */
#define LOST_TO_NEIGHBOURS 1.12f /* so much more is sown, because some stand too close */
/* which kind */
#define KIND_M 38.0f /* one kind keeps together over so far */
#define DRY_MOISTURE 5.0f
#define MOIST_MOISTURE 8.0f
#define SEA_WIND_M 6.0f /* above the sea: up to here salt wind, which only pines bear */
#define HEIGHTS_M 26.0f /* and from here on wind again */

enum {
    SALT_STAND = 11,
    SALT_KIND,
    SALT_SPOT,
    SALT_PLACE,
    SALT_CHOICE,
    SALT_SEED,
    SALT_BORDER,
    SALT_NEAR_EYE
};

typedef struct {
    int32_t *tree; /* by square of SPOT_M: one more than its number, 0: none */
    int32_t cols, rows;
} Spots;

static void plant_near_eye(Trees *trees, MappedLand land, const TreesPlan *plan);
static Tree tree_before(const Terrain *terrain, Vec2 on, uint32_t own);
static bool is_clear_of_all(const Trees *trees, Vec2 at);
static bool hides_the_fall(const TreesPlan *plan, Vec2 at);
static bool hides_the_pond(MappedLand land, Vec2 at);
static float wooded_at(const Biomes *biomes, Vec2 at);
static float trees_per_m2_at(MappedLand land, const TreesPlan *plan, Vec2 at, float wooded);
static bool is_clear_of_others(const Trees *trees, const Spots *spots, int32_t col, int32_t row,
                               Vec2 at);
static bool is_free_ground(MappedLand land, const TreesPlan *plan, Vec2 at);
static bool can_stand_on(Biome biome);
static TreeKind kind_at(MappedLand land, const TreesPlan *plan, Vec2 at, float wooded,
                        uint32_t bits);
static float ramp(float v, float from, float to);

void trees_plant(Trees *trees, MappedLand land, const TreesPlan *plan) {
    Spots spots = { .cols = (int32_t)(land.terrain->last_x_m / SPOT_M),
                    .rows = (int32_t)(land.terrain->last_y_m / SPOT_M) };
    spots.tree = calloc((size_t)spots.cols * (size_t)spots.rows, sizeof *spots.tree);
    if (!spots.tree) {
        fprintf(stderr, "trees: out of memory, none are planted\n");
        return;
    }
    const uint32_t seed = plan->seed;
    for (int32_t i = 0; i < spots.cols * spots.rows; i++) {
        const int32_t col = i % spots.cols, row = i / spots.cols;
        const uint32_t place = hash2_u32(col, row, seed + SALT_PLACE);
        const Vec2 at = { ((float)col + unit_from_u32(place)) * SPOT_M,
                          ((float)row + unit_from_u32(hash_u32(place))) * SPOT_M };
        if (biomes_at(land.biomes, at.x, at.y) == BIOME_SEA) { /* PERF: half of the map */
            continue;
        }
        const float wooded = wooded_at(land.biomes, at);
        const float chance = trees_per_m2_at(land, plan, at, wooded) * SPOT_M * SPOT_M;
        if (hash_unit(col, row, seed + SALT_SPOT) >= chance || !is_free_ground(land, plan, at) ||
            !is_clear_of_others(trees, &spots, col, row, at)) {
            continue;
        }
        const uint32_t own = hash2_u32(col, row, seed + SALT_SEED);
        const TreeSort sort = { kind_at(land, plan, at, wooded,
                                        hash2_u32(col, row, seed + SALT_CHOICE)),
                                1 - ramp(wooded, 0.15f, 0.85f), own };
        const Tree tree =
            tree_grown(sort, (Vec3){ at.x, at.y, terrain_height(land.terrain, at.x, at.y) });
        trees_add(trees, &tree);
        spots.tree[i] = trees->count;
    }
    free(spots.tree);
    plant_near_eye(trees, land, plan);
}

static void plant_near_eye(Trees *trees, MappedLand land, const TreesPlan *plan) {
    enum { TRIES = 4 };
    for (int32_t p = 0; p < PLACE_COUNT; p++) {
        const PathSpan way = land.biomes->paths[p];
        float gone_m = 0;
        for (int32_t i = way.first + 1; i < way.first + way.count; i++) {
            const Vec2 on = land.biomes->path_points[i];
            gone_m += vec2_len(vec2_sub(on, land.biomes->path_points[i - 1]));
            /* by the place, not by the path: some run together */
            const uint32_t own = hash2_u32(floor_to_i32(on.x / NEAR_EYE_EVERY_M),
                                           floor_to_i32(on.y / NEAR_EYE_EVERY_M),
                                           plan->seed + SALT_NEAR_EYE);
            bool stands = gone_m < NEAR_EYE_EVERY_M || unit_from_u32(own) > NEAR_EYE_SHARE;
            gone_m = gone_m < NEAR_EYE_EVERY_M ? gone_m : 0;
            for (int32_t k = 0; k < TRIES && !stands; k++) {
                const Tree tree = tree_before(land.terrain, on, hash2_u32(k, 0, own));
                const Vec2 at = { tree.foot.x, tree.foot.y };
                stands = is_free_ground(land, plan, at) && is_clear_of_all(trees, at);
                if (stands) {
                    trees_add(trees, &tree);
                }
            }
        }
    }
}

/* one that shows its top to who sees her stand there, at the usual distance of the camera */
static Tree tree_before(const Terrain *terrain, Vec2 on, uint32_t own) {
    const Orbit usual = orbit_start((Vec3){ on.x, on.y, terrain_height(terrain, on.x, on.y) });
    const OrbitView view = orbit_view(&usual, terrain, 1);
    const Vec2 ahead = { cosf(usual.yaw_rad), sinf(usual.yaw_rad) };
    const float slope = tanf(asinf(-view.fwd.z) + ORBIT_HALF_VIEW - NEAR_EYE_SHOWS_RAD);
    const float side = 2 * unit_from_u32(hash_u32(own + 1)) - 1;
    const TreeKind kind = unit_from_u32(hash_u32(own + 2)) < 0.6f ? TREE_PINE : TREE_MAPLE;
    Tree tree = tree_grown((TreeSort){ kind, 0.5f, own }, view.eye);
    for (int32_t again = 0; again < 3; again++) { /* the ground there is not level */
        const float ground_m = terrain_height(terrain, tree.foot.x, tree.foot.y);
        const float from_eye_m = clampf((view.eye.z - ground_m - tree.height_m) / slope, 3, 13);
        tree.foot.x = view.eye.x + ahead.x * from_eye_m + view.right.x * side * NEAR_EYE_ASIDE_M;
        tree.foot.y = view.eye.y + ahead.y * from_eye_m + view.right.y * side * NEAR_EYE_ASIDE_M;
    }
    tree.foot.z = terrain_height(terrain, tree.foot.x, tree.foot.y);
    return tree;
}

static bool is_clear_of_all(const Trees *trees, Vec2 at) {
    for (int32_t i = 0; i < trees->count; i++) {
        const Vec3 other = trees->items[i].foot;
        if (vec2_len(vec2_sub(at, (Vec2){ other.x, other.y })) < APART_M) {
            return false;
        }
    }
    return true;
}

/* the share of forest round a place, 0..1 */
static float wooded_at(const Biomes *biomes, Vec2 at) {
    enum { WAYS = 8 };
    float sum = 0;
    for (int32_t i = 0; i < 2 * WAYS; i++) {
        const float turn = 2 * PI_F * ((float)i + 0.5f * (float)(i / WAYS)) / WAYS;
        const float out_m = i < WAYS ? EDGE_M : 0.5f * EDGE_M;
        sum +=
            biomes_at(biomes, at.x + out_m * cosf(turn), at.y + out_m * sinf(turn)) == BIOME_FOREST;
    }
    return sum / (2 * WAYS);
}

static float trees_per_m2_at(MappedLand land, const TreesPlan *plan, Vec2 at, float wooded) {
    const uint32_t border =
        hash2_u32(floor_to_i32(at.x * 8), floor_to_i32(at.y * 8), plan->seed + SALT_BORDER);
    const Biome biome = biomes_spot(land.biomes, at, border);
    const float inside = BIOME_DENSITY[BIOME_FOREST].trees_per_m2 * LOST_TO_NEIGHBOURS;
    if (biome == BIOME_BAMBOO) { /* the grove closes over them */
        return 0;
    }
    const NamedPlace village = land.biomes->places[PLACE_VILLAGE];
    if (plan->village && vec2_len(vec2_sub(at, village.at_m)) < village.radius_m) {
        return VILLAGE_TREES_PER_M2;
    }
    if (biome != BIOME_FOREST) {
        const bool is_meadow = biome == BIOME_MEADOW;
        return BIOME_DENSITY[biome].trees_per_m2 +
               (is_meadow ? inside * OUTSIDE_SHARE * ramp(wooded, 0, 0.5f) : 0);
    }
    const float stand = ramp(noise2(at.x / STAND_M, at.y / STAND_M, plan->seed + SALT_STAND),
                             STAND_LOW, STAND_HIGH);
    return inside * lerpf(GLADE_SHARE, STAND_SHARE, stand) *
           lerpf(EDGE_SHARE, 1, ramp(wooded, 0.5f, 1));
}

static bool is_free_ground(MappedLand land, const TreesPlan *plan, Vec2 at) {
    enum { WAYS = 8 };
    const TerrainSample ground = terrain_sample(land.terrain, at.x, at.y);
    const NamedPlace *places = land.biomes->places;
    if ((float)ground.height_m < land.terrain->sea_level_m + SHORE_M ||
        vec2_len((Vec2){ ground.slope_x, ground.slope_y }) > STEEP ||
        vec2_len(vec2_sub(at, plan->home_m)) < TREES_HOME_CLEAR_M ||
        !can_stand_on(biomes_at(land.biomes, at.x, at.y)) ||
        (plan->village && village_covers(plan->village, at, HOUSE_CLEAR_M)) ||
        hides_the_fall(plan, at) || hides_the_pond(land, at) ||
        (land.biomes->biome &&
         vec2_len(vec2_sub(at, places[PLACE_SHRINE].at_m)) < SHRINE_CLEAR_M)) {
        return false;
    }
    for (int32_t i = 0; i < WAYS; i++) {
        const float turn = 2 * PI_F * (float)i / WAYS;
        const Vec2 beside = { at.x + KEEP_OFF_M * cosf(turn), at.y + KEEP_OFF_M * sinf(turn) };
        if (!can_stand_on(biomes_at(land.biomes, beside.x, beside.y))) {
            return false;
        }
    }
    return true;
}

static bool can_stand_on(Biome biome) {
    return biome == BIOME_MEADOW || biome == BIOME_FOREST || biome == BIOME_WETLAND ||
           biome == BIOME_VILLAGE;
}

static bool hides_the_pond(MappedLand land, Vec2 at) {
    const Vec2 off = vec2_sub(at, land.biomes->places[PLACE_POND].at_m);
    const Orbit usual = orbit_start((Vec3){ 0, 0, 0 });
    const Vec2 ahead = { cosf(usual.yaw_rad), sinf(usual.yaw_rad) };
    return land.biomes->biome && vec2_len(off) < POND_SIGHT_M && vec2_dot(off, ahead) < 0;
}

static bool hides_the_fall(const TreesPlan *plan, Vec2 at) {
    const Waterfall *fall = plan->fall;
    if (!fall || !fall->is_there) {
        return false;
    }
    const Vec2 pool = waterfall_world(fall, (Vec2){ FALL_POOL_AT_M, 0 });
    const Vec2 off = vec2_sub(at, pool);
    const Orbit usual = orbit_start((Vec3){ 0, 0, 0 });
    const Vec2 ahead = { cosf(usual.yaw_rad), sinf(usual.yaw_rad) };
    const float before_m = -vec2_dot(off, ahead);
    bool hides = vec2_len(vec2_sub(at, (Vec2){ fall->lip.x, fall->lip.y })) < FALL_CLEAR_M ||
                 (before_m > 0 && before_m < FALL_SIGHT_M &&
                  fabsf(off.x * ahead.y - off.y * ahead.x) < FALL_SIGHT_HALF_M);
    for (int32_t i = 0; i < fall->line_count && !hides; i++) {
        hides = vec2_len(vec2_sub(at, fall->line[i].at)) < FALL_STREAM_CLEAR_M;
    }
    return hides;
}

static bool is_clear_of_others(const Trees *trees, const Spots *spots, int32_t col, int32_t row,
                               Vec2 at) {
    for (int32_t y = row - 1; y <= row; y++) {
        for (int32_t x = col - 1; x <= col + 1; x++) {
            if (x < 0 || y < 0 || x >= spots->cols || spots->tree[x + y * spots->cols] == 0) {
                continue;
            }
            const Vec3 other = trees->items[spots->tree[x + y * spots->cols] - 1].foot;
            if (vec2_len(vec2_sub(at, (Vec2){ other.x, other.y })) < APART_M) {
                return false;
            }
        }
    }
    return true;
}

/* Pines where it is dry, salty or windy, cedars in the moist inside of a forest, trees with leaves
 * at its edge and along the water. Neighbours are mostly of one kind. */
static TreeKind kind_at(MappedLand land, const TreesPlan *plan, Vec2 at, float wooded,
                        uint32_t bits) {
    const Biomes *biomes = land.biomes;
    const float moisture =
        biomes->moisture ? (float)biomes->moisture[biomes_post(biomes, at.x, at.y)] / MOISTURE_STEPS
                         : DRY_MOISTURE;
    const float moist = ramp(moisture, DRY_MOISTURE, MOIST_MOISTURE);
    const float up_m = terrain_height(land.terrain, at.x, at.y) - land.terrain->sea_level_m;
    const float windy = fmaxf(1 - ramp(up_m, 0.5f * SEA_WIND_M, SEA_WIND_M),
                              ramp(up_m, HEIGHTS_M, 1.5f * HEIGHTS_M));
    const float together =
        noise2(at.x / KIND_M, at.y / KIND_M, plan->seed + SALT_KIND) - 0.5f; /* +- 0.3 */
    const float edge = 1 - ramp(wooded, 0.4f, 0.95f);
    const float share[TREE_KINDS] = {
        [TREE_PINE] = fmaxf(0.35f + 0.8f * windy - 0.2f * moist - 1.6f * together, 0.03f),
        [TREE_CEDAR] =
            fmaxf(0.45f + 0.3f * moist + 2.2f * together, 0.03f) * (1 - edge) * (1 - 0.8f * windy),
        [TREE_MAPLE] = (0.12f + 0.30f * edge + 0.10f * moist) * (1 - 0.7f * windy),
        [TREE_CHERRY] = (0.06f + 0.30f * edge) * (1 - 0.7f * windy),
    };
    float all = 0;
    for (int32_t kind = 0; kind < TREE_KINDS; kind++) {
        all += share[kind];
    }
    float left = unit_from_u32(bits) * all;
    for (int32_t kind = 0; kind < TREE_CHERRY; kind++) {
        left -= share[kind];
        if (left < 0) {
            return (TreeKind)kind;
        }
    }
    return TREE_CHERRY; /* no weeping one grows wild */
}

static float ramp(float v, float from, float to) {
    return clampf((v - from) / (to - from), 0, 1);
}
