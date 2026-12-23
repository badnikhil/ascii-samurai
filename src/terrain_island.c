#include "terrain_island.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "noise.h"
#include "rng.h"
#include "terrain_erosion.h"

/* the plan: posts 4 m apart */
#define PLAN_SPACING_M 4
#define PLAN_POSTS (ISLAND_POSTS / PLAN_SPACING_M)
#define PLAN_CELLS (PLAN_POSTS * PLAN_POSTS)
/* the largest plan coordinate whose four spline posts are all on the plan */
#define PLAN_LAST ((float)(PLAN_POSTS - 3) - 0.01f)

/* the coast: metres inland from a stretched circle, bent by noise */
#define ISLAND_CENTRE_X_M 512.0f
#define ISLAND_CENTRE_Y_M 530.0f
#define ISLAND_RADIUS_M 378.0f
#define ISLAND_STRETCH_X 1.18f
#define ISLAND_CORE_M 250.0f /* no inlet reaches nearer to the centre than this */
#define COAST_BEND_M 330.0f  /* times noise of -1..1, one sigma 0.2 */
#define COAST_BEND_SIZE_M 230.0f
/* towards the edge of the map the land sinks, so the sea closes the world on all sides */
#define EDGE_WIDTH_M 140.0f
#define EDGE_SINKING_M 300.0f
#define BAY_X_M 600.0f
#define BAY_Y_M 130.0f
#define BAY_RADIUS_M 210.0f
#define BAY_DEPTH_M 230.0f
#define HOME_RADIUS_M 160.0f
#define HOME_INLAND_M 95.0f

/* the uplift of a round, metres */
#define UPLIFT_M 9.0f
#define START_UNEVEN_SIZE_M 40.0f /* the land the rivers start on: 3 m high and uneven */
#define UPLIFT_LOWLAND 0.22f      /* of UPLIFT_M, away from the ridge */
#define UPLIFT_MIN 0.02f
#define RIDGE_Y_M 600.0f
#define RIDGE_BEND_M 110.0f
#define RIDGE_BEND_SIZE_M 300.0f
#define RIDGE_HALF_WIDTH_M 230.0f
#define RIDGE_HALF_LENGTH_M 450.0f
#define UPLIFT_PATCHES 1.3f
#define UPLIFT_PATCH_SIZE_M 130.0f
#define PLAIN_RADIUS_M 170.0f
#define PLAIN_LOWERING 0.55f

/* the shore */
#define BEACH_SLOPE 0.055f        /* 3 degrees */
#define STEEP_SHORE_SLOPE 0.5f    /* added where the shore is steep */
#define SHORE_CURVE_PER_M 0.0012f /* the bound on the land's height steepens inland */
#define SHORE_TYPE_SIZE_M 170.0f
#define SHORE_CONTRAST 2.2f
#define SHORE_MIN_SLOPE 0.02f
#define SEA_BED_DEPTH_M 14.0f
#define SEA_BED_HALF_M 110.0f /* half of that depth is reached this far out */
#define WATER_EDGE_M 0.05f    /* the last land stands this high, the first sea is this deep */

/* small relief */
#define VALLEY_WANDER_M 14.0f /* hides the straight lines rivers take on the plan */
#define VALLEY_WANDER_SIZE_M 50.0f
#define COAST_WANDER_M 6.0f
#define COAST_WANDER_SIZE_M 30.0f
#define KNOLL_SIZE_M 24.0f
#define KNOLL_M 0.5f          /* on low land */
#define KNOLL_PER_M 0.06f     /* more for each metre above the sea */
#define KNOLL_FULL_AT_M 60.0f /* from the coast */

#define MAX_SLOPE 0.78f /* 38 degrees: about where loose stony ground slides */

static const RiverErosion PLAN_RIVERS = { .incision = 0.6f, .hillslope_m2 = 1000, .rounds = 20 };
/* opens the pits that drawing out the plan leaves in narrow valleys, and cuts gullies */
static const RiverErosion FINE_RIVERS = { .incision = 0.04f, .hillslope_m2 = 0, .rounds = 1 };

/* each noise field has its own seed, derived from its place here; append only, or every island
 * changes */
typedef enum {
    FIELD_COAST,
    FIELD_RIDGE,
    FIELD_UPLIFT,
    FIELD_START,
    FIELD_SHORE_TYPE, /* from here on: sampled at every post, by the row */
    FIELD_WANDER_X,
    FIELD_WANDER_Y,
    FIELD_COAST_WANDER,
    FIELD_KNOLLS,
    FIELD_COUNT
} Field;

static const struct {
    float size_m; /* of the largest features */
    int32_t octaves;
} FIELDS[FIELD_COUNT] = {
    [FIELD_COAST] = { COAST_BEND_SIZE_M, 5 },
    [FIELD_RIDGE] = { RIDGE_BEND_SIZE_M, 3 },
    [FIELD_UPLIFT] = { UPLIFT_PATCH_SIZE_M, 4 },
    [FIELD_START] = { START_UNEVEN_SIZE_M, 4 },
    [FIELD_SHORE_TYPE] = { SHORE_TYPE_SIZE_M, 2 },
    [FIELD_WANDER_X] = { VALLEY_WANDER_SIZE_M, 3 },
    [FIELD_WANDER_Y] = { VALLEY_WANDER_SIZE_M, 3 },
    [FIELD_COAST_WANDER] = { COAST_WANDER_SIZE_M, 3 },
    [FIELD_KNOLLS] = { KNOLL_SIZE_M, 4 },
};

typedef struct {
    uint32_t seed;
    float inland_m[PLAN_CELLS]; /* about the distance to the coast; below 0 is sea */
    float uplift_m[PLAN_CELLS];
    float land_m[PLAN_CELLS];                   /* heights */
    float field_row[FIELD_COUNT][ISLAND_POSTS]; /* the fields along the row being drawn out */
    float scratch[ISLAND_POSTS];
} Plan;

static void plan_make(Plan *plan, Drainage *drainage);
static void measure_inland(Plan *plan);
static float plan_inland(uint32_t seed, float x_m, float y_m);
static float plan_uplift(uint32_t seed, float x_m, float y_m);
static void draw_out(Plan *plan, Terrain *t);
static void sample_field_row(Plan *plan, Field field, float y_m);
static float drawn_out_height(const Plan *plan, int32_t x, int32_t y);
static float shore_height_limit(float shore_type, float inland_m);
static float sea_bed_height(float offshore_m);
static float plan_sample(const float *field, float x_m, float y_m);
static float spline(const float posts[4], float t);
static float field_noise(uint32_t seed, Field field, float x_m, float y_m);
static uint32_t field_seed(uint32_t seed, Field field);
static float bump(float dx_m, float dy_m, float radius_m);
static float smooth_step(float t);
static void soften(Terrain *t, float *scratch);
static void store_catchments(Terrain *t, const Drainage *drainage);

bool terrain_generate(Terrain *t, uint32_t seed) {
    Plan *plan = malloc(sizeof *plan);
    Drainage drainage = { 0 };
    *t = (Terrain){ 0 };
    if (!plan) {
        fprintf(stderr, "terrain: cannot allocate the island's plan\n");
        return false;
    }
    bool ready = drainage_init(&drainage, ISLAND_POSTS * ISLAND_POSTS) &&
                 terrain_init(t, ISLAND_POSTS, ISLAND_POSTS) && terrain_add_catchments(t);
    if (ready) {
        plan->seed = rng_stream_seed(seed, RNG_STREAM_TERRAIN);
        plan_make(plan, &drainage);
        draw_out(plan, t);
        HeightGrid posts = { t->height, t->posts_x, t->posts_y, 1 };
        terrain_erode_rivers(&drainage, posts, &FINE_RIVERS);
        soften(t, plan->scratch);
        terrain_limit_slope(posts, MAX_SLOPE);
        drainage_route(&drainage, posts);
        store_catchments(t, &drainage);
        t->sea_level_m = TERRAIN_SEA_LEVEL_M;
        terrain_update_height_bounds(t);
    } else {
        terrain_shutdown(t);
    }
    drainage_free(&drainage);
    free(plan);
    return ready;
}

static void plan_make(Plan *plan, Drainage *drainage) {
    for (int32_t i = 0; i < PLAN_CELLS; i++) {
        float x_m = (float)(i % PLAN_POSTS * PLAN_SPACING_M);
        float y_m = (float)(i / PLAN_POSTS * PLAN_SPACING_M);
        plan->inland_m[i] = plan_inland(plan->seed, x_m, y_m);
        plan->uplift_m[i] = UPLIFT_M * plan_uplift(plan->seed, x_m, y_m);
        float uneven = field_noise(plan->seed, FIELD_START, x_m, y_m);
        plan->land_m[i] = plan->inland_m[i] > 0 ? 3 + uneven : plan->inland_m[i];
    }
    HeightGrid land = { plan->land_m, PLAN_POSTS, PLAN_POSTS, PLAN_SPACING_M };
    RiverErosion rivers = PLAN_RIVERS;
    rivers.uplift_m = plan->uplift_m;
    terrain_erode_rivers(drainage, land, &rivers);
    measure_inland(plan);
}

/* The rivers turned sea without a way out into land, so the distance to the coast is measured anew:
 * a value that climbs by at most 1 per metre from the shore is that distance. The sea keeps its
 * own, which its bed follows. */
static void measure_inland(Plan *plan) {
    float *inland_m = plan->inland_m, *land_m = plan->land_m;
    for (int32_t i = 0; i < PLAN_CELLS; i++) {
        inland_m[i] = land_m[i] < 0 ? fmaxf(land_m[i], -PLAN_SPACING_M) : ISLAND_POSTS;
    }
    terrain_limit_slope((HeightGrid){ inland_m, PLAN_POSTS, PLAN_POSTS, PLAN_SPACING_M }, 1);
    for (int32_t i = 0; i < PLAN_CELLS; i++) {
        inland_m[i] = land_m[i] < 0 ? land_m[i] : inland_m[i];
        land_m[i] = fmaxf(land_m[i], 0);
    }
}

static float plan_inland(uint32_t seed, float x_m, float y_m) {
    float dx_m = (x_m - ISLAND_CENTRE_X_M) / ISLAND_STRETCH_X, dy_m = y_m - ISLAND_CENTRE_Y_M;
    float from_centre_m = sqrtf(dx_m * dx_m + dy_m * dy_m);
    float bend = field_noise(seed, FIELD_COAST, x_m, y_m);
    float inland_m = ISLAND_RADIUS_M - from_centre_m + COAST_BEND_M * bend;
    inland_m = fmaxf(inland_m, ISLAND_CORE_M - from_centre_m);
    inland_m -= BAY_DEPTH_M * bump(x_m - BAY_X_M, y_m - BAY_Y_M, BAY_RADIUS_M);
    float at_home = bump(x_m - ISLAND_HOME_X_M, y_m - ISLAND_HOME_Y_M, HOME_RADIUS_M);
    inland_m = lerpf(inland_m, HOME_INLAND_M, at_home);
    float last_m = ISLAND_POSTS - 1;
    float edge_m = fminf(fminf(x_m, last_m - x_m), fminf(y_m, last_m - y_m));
    float to_edge = clampf(1 - edge_m / EDGE_WIDTH_M, 0, 1);
    return inland_m - EDGE_SINKING_M * to_edge * to_edge;
}

static float plan_uplift(uint32_t seed, float x_m, float y_m) {
    float bend = field_noise(seed, FIELD_RIDGE, x_m, 0);
    float off_ridge = fabsf(y_m - RIDGE_Y_M - RIDGE_BEND_M * bend) / RIDGE_HALF_WIDTH_M;
    float along = (x_m - ISLAND_CENTRE_X_M) / RIDGE_HALF_LENGTH_M;
    float ridge = smooth_step(1 - off_ridge) * fmaxf(1 - along * along, 0);
    float patches = field_noise(seed, FIELD_UPLIFT, x_m, y_m);
    float uplift = lerpf(UPLIFT_LOWLAND, 1, ridge) * (1 + UPLIFT_PATCHES * patches);
    float plain = bump(x_m - ISLAND_HOME_X_M, y_m - ISLAND_HOME_Y_M, PLAIN_RADIUS_M);
    return fmaxf(uplift * (1 - PLAIN_LOWERING * smooth_step(1.5f * plain)), UPLIFT_MIN);
}

static void draw_out(Plan *plan, Terrain *t) {
    float *post = t->height;
    for (int32_t y = 0; y < t->posts_y; y++) {
        for (int32_t field = FIELD_SHORE_TYPE; field < FIELD_COUNT; field++) {
            sample_field_row(plan, (Field)field, (float)y);
        }
        for (int32_t x = 0; x < t->posts_x; x++) {
            *post++ = drawn_out_height(plan, x, y);
        }
    }
}

/* field_noise at every post of a row.
 * PERF: noise by the row takes the island from 0.68 s to 0.55 s. */
static void sample_field_row(Plan *plan, Field field, float y_m) {
    float *out = plan->field_row[field];
    float amplitude = 1, amplitude_sum = 0, per_m = 1 / FIELDS[field].size_m;
    memset(out, 0, sizeof plan->field_row[field]);
    for (int32_t octave = 0; octave < FIELDS[field].octaves; octave++) {
        NoiseRow row = { .x0 = (float)octave * FBM_OCTAVE_SHIFT_X,
                         .y = y_m * per_m + (float)octave * FBM_OCTAVE_SHIFT_Y,
                         .dx = per_m,
                         .seed = field_seed(plan->seed, field) +
                                 (uint32_t)octave * FBM_OCTAVE_SEED_STEP };
        noise2_row(plan->scratch, ISLAND_POSTS, row);
        for (int32_t i = 0; i < ISLAND_POSTS; i++) {
            out[i] += amplitude * (2 * plan->scratch[i] - 1);
        }
        amplitude_sum += amplitude;
        amplitude *= FBM_GAIN;
        per_m *= FBM_LACUNARITY;
    }
    for (int32_t i = 0; i < ISLAND_POSTS; i++) {
        out[i] /= amplitude_sum;
    }
}

/* Soil creep: every post moves to the 1-2-1 mean of its row, then of its column, so a gully is a
 * hollow and not a trench one post wide. The sea bed takes no part, or the coast would move. */
static void soften(Terrain *t, float *scratch) {
    const int32_t cols = t->posts_x, strides[2] = { 1, cols };
    for (int32_t axis = 0; axis < 2; axis++) {
        int32_t stride = strides[axis];
        for (int32_t line = 0; line < cols; line++) {
            float *post = t->height + (ptrdiff_t)line * strides[1 - axis];
            for (int32_t i = 1; i < cols - 1; i++) {
                float *here = post + i * stride;
                bool dry = here[-stride] >= 0 && here[0] >= 0 && here[stride] >= 0;
                scratch[i] = dry ? (here[-stride] + 2 * here[0] + here[stride]) / 4 : here[0];
            }
            for (int32_t i = 1; i < cols - 1; i++) {
                post[i * stride] = scratch[i];
            }
        }
    }
}

static float drawn_out_height(const Plan *plan, int32_t x, int32_t y) {
    const float x_m = (float)x, y_m = (float)y;
    float ragged = plan->field_row[FIELD_COAST_WANDER][x];
    float inland_m = plan_sample(plan->inland_m, x_m, y_m) + COAST_WANDER_M * ragged;
    if (inland_m <= 0) {
        return sea_bed_height(-inland_m);
    }
    float land_m =
        plan_sample(plan->land_m, x_m + VALLEY_WANDER_M * plan->field_row[FIELD_WANDER_X][x],
                    y_m + VALLEY_WANDER_M * plan->field_row[FIELD_WANDER_Y][x]);
    float knoll_m = (KNOLL_M + KNOLL_PER_M * land_m) * plan->field_row[FIELD_KNOLLS][x];
    land_m += knoll_m * smooth_step(inland_m / KNOLL_FULL_AT_M);
    land_m = fmaxf(land_m, inland_m * SHORE_MIN_SLOPE);
    float limit_m = shore_height_limit(plan->field_row[FIELD_SHORE_TYPE][x], inland_m);
    return WATER_EDGE_M + fminf(land_m, limit_m);
}

/* some shores are beaches, others rise at once */
static float shore_height_limit(float shore_type, float inland_m) {
    float beach = smooth_step(0.5f + SHORE_CONTRAST * shore_type);
    float slope = BEACH_SLOPE + STEEP_SHORE_SLOPE * (1 - beach);
    return inland_m * (slope + SHORE_CURVE_PER_M * inland_m);
}

static float sea_bed_height(float offshore_m) {
    return -WATER_EDGE_M - SEA_BED_DEPTH_M * offshore_m / (offshore_m + SEA_BED_HALF_M);
}

/* a cubic B-spline through the plan: no crease at the plan's posts */
static float plan_sample(const float *field, float x_m, float y_m) {
    float x = clampf(x_m / PLAN_SPACING_M, 1, PLAN_LAST),
          y = clampf(y_m / PLAN_SPACING_M, 1, PLAN_LAST);
    int32_t col = (int32_t)x, row = (int32_t)y;
    float along_x[4];
    for (int32_t i = 0; i < 4; i++) {
        along_x[i] = spline(field + (row - 1 + i) * PLAN_POSTS + col - 1, x - (float)col);
    }
    return spline(along_x, y - (float)row);
}

/* the uniform cubic B-spline between posts[1] (t = 0) and posts[2] (t = 1) */
static float spline(const float posts[4], float t) {
    float u = 1 - t;
    float sum = u * u * u * posts[0] + (3 * t * t * t - 6 * t * t + 4) * posts[1] +
                (3 * u * u * u - 6 * u * u + 4) * posts[2] + t * t * t * posts[3];
    return sum / 6;
}

/* -1..1, mean 0, one sigma about 0.2 */
static float field_noise(uint32_t seed, Field field, float x_m, float y_m) {
    float size_m = FIELDS[field].size_m;
    return 2 * fbm2(x_m / size_m, y_m / size_m, field_seed(seed, field), FIELDS[field].octaves) - 1;
}

static uint32_t field_seed(uint32_t seed, Field field) {
    return hash2_u32((int32_t)seed, (int32_t)field, 0);
}

/* 1 in the middle, 0 from radius_m on, smooth in between */
static float bump(float dx_m, float dy_m, float radius_m) {
    float inside = fmaxf(1 - (dx_m * dx_m + dy_m * dy_m) / (radius_m * radius_m), 0);
    return inside * inside;
}

static float smooth_step(float t) {
    t = clampf(t, 0, 1);
    return t * t * (3 - 2 * t);
}

static void store_catchments(Terrain *t, const Drainage *drainage) {
    size_t posts = (size_t)t->posts_x * (size_t)t->posts_y;
    for (size_t i = 0; i < posts; i++) {
        float steps = sqrtf(drainage->catchment_m2[i]) * CATCHMENT_STEPS_PER_M + 0.5f;
        t->catchment[i] = (uint16_t)fminf(steps, UINT16_MAX);
    }
}
