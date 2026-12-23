#include "grass_wind.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "hash.h"

/* PERF: built twice, the loader takes the AVX2 copy where the CPU has it; the bits are the same */
#define ROW_CLONES __attribute__((target_clones("avx2", "default")))

/* added to a divisor, where a bare cell or still air would make it 0 */
#define BARE_CM 1e-3f
#define CALM_MPS 1e-6f

#define EDDY_SALT 0x65646479u
/* the numbers -1/2 .. 1/2 have a spread of 1 / sqrt(12), the weighted sum of nine 6 times that */
#define EDDY_UNIT_SPREAD (3.4641016f / 6)

enum {
    LENGTHS = UINT8_MAX + 1,
    /* rows: the wind is read at every other one and is the mean of its neighbours between, 0.25 m
     * from each, where the shortest gusts are 5 m long */
    READ_EVERY = 2,
    EDDY_WRAP = GRASS_EDDY_CELLS - 1 /* what of a cell number counts in the pattern */
};

/* The neighbours a tuft stands behind: the one along x and the one along y, each with its share of
 * the heading's square. The shares add up to 1 and a side changes when its share is 0, so nothing
 * jumps when the wind turns. */
typedef struct {
    int32_t step_x, step_y; /* cells upwind */
    float share_x, share_y;
} Upwind;

typedef struct { /* how far the pattern of eddies has drifted: whole cells, and the rest */
    int32_t cols, rows;
    float east, north;
} EddyDrift;

typedef struct {                /* what all tufts have in common in a step */
    float share_at_cm[LENGTHS]; /* of the wind at 10 m, at the tip of a tuft of this length */
    Upwind upwind;
    EddyDrift drift;
} WindStep;

typedef struct { /* the wind at 10 m over the cells of a row, m/s */
    float u[GROUND_ACTIVE_COLS], v[GROUND_ACTIVE_COLS];
} WindOfRow;

typedef struct { /* a tuft feels the mean of the two */
    const WindOfRow *south, *north;
} WindBeside;

typedef struct {
    int32_t cols;
    const uint8_t *length_cm, *max_length_cm;
    const uint8_t *upwind_x_cm, *upwind_y_cm; /* the lengths of the neighbours upwind */
    const float *share;                       /* of the wind at 10 m, by the length */
    const float *eddies;
} TuftRow;

static WindStep wind_step_of(const WindField *wind);
static Upwind upwind_of(Vec2 mean_mps);
static EddyDrift eddy_drift_of(const WindField *wind);
static void read_wind(const WindField *wind, GroundRect rect, int32_t iy, WindOfRow *out);
static void bend_row(const Grass *grass, GroundRect rect, int32_t iy, const WindStep *step,
                     WindBeside wind);
static void read_upwind_x(const Grass *grass, GroundRect row, int32_t step_x, uint8_t *out_cm);
static void read_eddies(const GrassEddies *eddies, EddyDrift drift, GroundCell west,
                        float *restrict out);
static void bend_tufts(const TuftRow *tufts, Upwind upwind, WindBeside wind,
                       float *restrict target_x, float *restrict target_y, float *restrict air_mps);

/* white noise, smoothed by 1-2-1 along both axes */
void grass_eddies_init(GrassEddies *eddies, uint32_t seed) {
    for (int32_t cell = 0; cell < GRASS_EDDY_CELLS * GRASS_EDDY_CELLS; cell++) {
        const int32_t ix = cell % GRASS_EDDY_CELLS, iy = cell / GRASS_EDDY_CELLS;
        float sum = 0;
        for (int32_t i = 0; i < 9; i++) {
            const int32_t dx = i % 3 - 1, dy = i / 3 - 1;
            const float noise =
                hash_unit((ix + dx) & EDDY_WRAP, (iy + dy) & EDDY_WRAP, seed ^ EDDY_SALT);
            sum += (noise - 0.5f) * (float)((2 - abs(dx)) * (2 - abs(dy)));
        }
        eddies->at[iy][ix] = sum * EDDY_UNIT_SPREAD;
    }
}

void grass_step_wind(Grass *grass, const WindField *wind) {
    if (!grass->is_sown) {
        return;
    }
    grass_follow_ground(grass);
    const WindStep step = wind_step_of(wind);
    const GroundRect rect = ground_clip(grass->grid, grass->sway_rect);
    WindOfRow reads[2];
    read_wind(wind, rect, rect.iy0, &reads[0]);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy += READ_EVERY) {
        const int32_t nth = (iy - rect.iy0) / READ_EVERY;
        const WindOfRow *here = &reads[nth % 2];
        WindOfRow *north = &reads[(nth + 1) % 2];
        read_wind(wind, rect, iy + READ_EVERY, north);
        bend_row(grass, rect, iy, &step, (WindBeside){ here, here });
        bend_row(grass, rect, iy + 1, &step, (WindBeside){ here, north });
    }
}

static WindStep wind_step_of(const WindField *wind) {
    WindStep step = { .upwind = upwind_of(wind->mean_mps), .drift = eddy_drift_of(wind) };
    for (int32_t cm = 0; cm < LENGTHS; cm++) {
        step.share_at_cm[cm] =
            wind_height_factor((float)cm * GRASS_M_PER_CM, WIND_ROUGHNESS_SHORT_GRASS_M);
    }
    return step;
}

static Upwind upwind_of(Vec2 mean_mps) {
    const float speed_sq = vec2_dot(mean_mps, mean_mps);
    const float share_x = speed_sq > 0 ? mean_mps.x * mean_mps.x / speed_sq : 0;
    return (Upwind){ mean_mps.x > 0 ? -1 : 1, mean_mps.y > 0 ? -1 : 1, share_x, 1 - share_x };
}

static EddyDrift eddy_drift_of(const WindField *wind) {
    const double cells_per_m = (double)GROUND_CELLS_PER_M;
    const double east = wind->drift_x_m * cells_per_m, north = wind->drift_y_m * cells_per_m;
    const double cols = floor(east), rows = floor(north);
    return (EddyDrift){ (int32_t)fmod(cols, GRASS_EDDY_CELLS),
                        (int32_t)fmod(rows, GRASS_EDDY_CELLS), (float)(east - cols),
                        (float)(north - rows) };
}

static void read_wind(const WindField *wind, GroundRect rect, int32_t iy, WindOfRow *out) {
    const Vec2 west = ground_cell_centre((GroundCell){ rect.ix0, iy });
    const WindRow row = { west.x, west.y, GROUND_CELL_M, rect.ix1 - rect.ix0, 1 };
    wind_row(wind, row, out->u, out->v);
}

static void bend_row(const Grass *grass, GroundRect rect, int32_t iy, const WindStep *step,
                     WindBeside wind) {
    const GroundGrid *grid = grass->grid;
    const GroundCell west = { rect.ix0, iy };
    const int32_t stored = ground_index(grid, west.ix, west.iy);
    const int32_t awake = grass_sway_index(grass, west);
    const int32_t upwind_iy = iy + step->upwind.step_y;
    const bool has_upwind_y = ground_contains(grid, west.ix, upwind_iy);
    uint8_t upwind_x_cm[GROUND_ACTIVE_COLS];
    float share[GROUND_ACTIVE_COLS], eddies[GROUND_ACTIVE_COLS];
    for (int32_t col = 0; col < rect.ix1 - rect.ix0; col++) {
        share[col] = step->share_at_cm[grass->length_cm[stored + col]];
    }
    read_upwind_x(grass, (GroundRect){ rect.ix0, iy, rect.ix1, iy + 1 }, step->upwind.step_x,
                  upwind_x_cm);
    read_eddies(grass->eddies, step->drift, west, eddies);
    const TuftRow tufts = {
        .cols = rect.ix1 - rect.ix0,
        .length_cm = grass->length_cm + stored,
        .max_length_cm = grass->max_length_cm + stored,
        .upwind_x_cm = upwind_x_cm,
        .upwind_y_cm =
            grass->length_cm + (has_upwind_y ? ground_index(grid, west.ix, upwind_iy) : stored),
        .share = share,
        .eddies = eddies,
    };
    bend_tufts(&tufts, step->upwind, wind, grass->target_x + awake, grass->target_y + awake,
               grass->air_mps + awake);
}

/* the lengths of a row one cell on; a cell at the edge of the ground is its own neighbour */
static void read_upwind_x(const Grass *grass, GroundRect row, int32_t step_x, uint8_t *out_cm) {
    const uint8_t *here = grass->length_cm + ground_index(grass->grid, row.ix0, row.iy0);
    const int32_t cols = row.ix1 - row.ix0;
    const int32_t first = ground_contains(grass->grid, row.ix0 + step_x, row.iy0) ? 0 : 1;
    const int32_t end =
        ground_contains(grass->grid, row.ix1 - 1 + step_x, row.iy0) ? cols : cols - 1;
    memcpy(out_cm, here, (size_t)cols);
    memcpy(out_cm + first, here + first + step_x, (size_t)(end - first));
}

/* the pattern over the cells of a row, linear between the cells it has drifted from */
ROW_CLONES static void read_eddies(const GrassEddies *eddies, EddyDrift drift, GroundCell west,
                                   float *restrict out) {
    const float *restrict here = eddies->at[(west.iy - drift.rows) & EDDY_WRAP];
    const float *restrict south = eddies->at[(west.iy - drift.rows - 1) & EDDY_WRAP];
    float twice[2 * GRASS_EDDY_CELLS]; /* so that a row that starts anywhere does not wrap */
    for (int32_t i = 0; i < GRASS_EDDY_CELLS; i++) {
        twice[i] = lerpf(here[i], south[i], drift.north);
        twice[i + GRASS_EDDY_CELLS] = twice[i];
    }
    const float *restrict from = twice + ((west.ix - drift.cols - 1) & EDDY_WRAP);
    for (int32_t i = 0; i < GRASS_EDDY_CELLS; i++) {
        out[i] = lerpf(from[i + 1], from[i], drift.east);
    }
    for (int32_t col = GRASS_EDDY_CELLS; col < GROUND_ACTIVE_COLS; col += GRASS_EDDY_CELLS) {
        memcpy(out + col, out, GRASS_EDDY_CELLS * sizeof *out);
    }
}

/* A cut shoot is the stiffer against drag: its w^2 m L (grass_wind.h) goes with
 * (full length / length)^3.
 * PERF: gcc vectorises this loop only with the written fields as restrict parameters, the look-up
 * of the share outside it and -fno-math-errno: grass_step_wind 0.42 -> 0.11 ms (make bench,
 * 2026-12-23). */
ROW_CLONES static void bend_tufts(const TuftRow *tufts, Upwind upwind, WindBeside wind,
                                  float *restrict target_x, float *restrict target_y,
                                  float *restrict air_mps) {
    const int32_t cols = tufts->cols;
    const uint8_t *restrict length_cm = tufts->length_cm;
    const uint8_t *restrict full_cm = tufts->max_length_cm;
    const uint8_t *restrict upwind_x_cm = tufts->upwind_x_cm;
    const uint8_t *restrict upwind_y_cm = tufts->upwind_y_cm;
    const float *restrict share = tufts->share, *restrict eddies = tufts->eddies;
    const float *restrict south_u = wind.south->u, *restrict north_u = wind.north->u;
    const float *restrict south_v = wind.south->v, *restrict north_v = wind.north->v;
    for (int32_t col = 0; col < cols; col++) {
        const int32_t taller_cm = length_cm[col] + GRASS_LEE_TALLER_CM;
        const float lee_x = upwind_x_cm[col] > taller_cm ? upwind.share_x : 0;
        const float lee_y = upwind_y_cm[col] > taller_cm ? upwind.share_y : 0;
        const float lee = 1 - (1 - GRASS_LEE_SPEED) * (lee_x + lee_y);
        const float felt = share[col] * lee * (1 + GRASS_EDDY_SPREAD * eddies[col]);
        const float u = (south_u[col] + north_u[col]) * 0.5f * felt;
        const float v = (south_v[col] + north_v[col]) * 0.5f * felt;
        const float speed_sq = u * u + v * v, speed = sqrtf(speed_sq);
        const float left = (float)length_cm[col] / ((float)full_cm[col] + BARE_CM);
        const float drag = speed_sq * left * left * left / (GRASS_WIND_45_MPS * GRASS_WIND_45_MPS);
        const float lean_per_mps = grass_wind_lean_rad(drag) / (speed + CALM_MPS);
        target_x[col] = u * lean_per_mps;
        target_y[col] = v * lean_per_mps;
        air_mps[col] = speed;
    }
}
