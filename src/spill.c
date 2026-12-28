#include "spill.h"

#include <math.h>
#include <string.h>

#include "fnv.h"
#include "physics_constants.h"

#define N SPILL_CELLS
#define UNITS_PER_M (1000.0f * PUDDLES_UNITS_PER_MM)
#define POURS_WITHIN_M 0.42f
#define MANNING 0.025f       /* smooth bare earth, s/m^(1/3); from memory */
#define STICKS_M 0.0006f     /* a film so thin does not run */
#define DEEPEST_M 0.6f       /* a cell of the puddles holds no more */
#define RUNS_OFF_S 9.0f      /* what stands over the brim of a hollow is gone, as rain is */
#define STANDS_AFTER_S 14.0f
#define WALL_M 1.0f          /* no ground rises so much within a step */
#define EDGE_M 1.0f          /* a pour so near to the edge of a sheet begins a new one */

static int32_t cell_index(int32_t x, int32_t y) {
    return x + y * N;
}

static GroundCell cell_at(const Spill *spill, int32_t i) {
    return (GroundCell){ spill->from.ix + i % N, spill->from.iy + i / N };
}

/* a sheet round a place, with the water that lies there already */
static bool begin(Spill *spill, const Puddles *puddles, Vec2 at_m) {
    const GroundCell middle = ground_cell_of(at_m);
    memset(spill, 0, sizeof *spill);
    spill->from = (GroundCell){ middle.ix - N / 2, middle.iy - N / 2 };
    const GroundRect active = ground_clip(puddles->grid, puddles->grid->active);
    if (spill->from.ix < active.ix0 || spill->from.iy < active.iy0 ||
        spill->from.ix + N > active.ix1 || spill->from.iy + N > active.iy1) {
        return false;
    }
    for (int32_t i = 0; i < N * N; i++) {
        const Vec2 at = ground_cell_centre(cell_at(spill, i));
        spill->deep_m[i] = 0.001f * puddles_depth_mm(puddles, at);
    }
    spill->runs = true;
    return true;
}

static bool is_inside(const Spill *spill, Vec2 at_m) {
    const GroundCell cell = ground_cell_of(at_m);
    const int32_t edge = (int32_t)(EDGE_M / GROUND_CELL_M);
    const int32_t x = cell.ix - spill->from.ix, y = cell.iy - spill->from.iy;
    return spill->runs && x >= edge && y >= edge && x < N - edge && y < N - edge;
}

bool spill_pour(Spill *spill, const Puddles *puddles, Vec2 at_m, float litres) {
    if (!is_inside(spill, at_m) && !begin(spill, puddles, at_m)) {
        return false;
    }
    spill->quiet_s = 0;
    const GroundCell middle = ground_cell_of(at_m);
    const int32_t reach = 2;
    GroundCell cells[25];
    float weights[25], sum = 0;
    double lowest_m = (double)INFINITY;
    for (int32_t i = 0; i < 25; i++) {
        cells[i] = (GroundCell){ middle.ix + i % 5 - reach, middle.iy + i / 5 - reach };
        lowest_m = fmin(lowest_m, puddles_bed_m(puddles, cells[i]));
    }
    for (int32_t i = 0; i < 25; i++) {
        const float off_m = vec2_len(vec2_sub(ground_cell_centre(cells[i]), at_m));
        /* what stands there is a wall in the bed: the water goes beside it */
        const bool is_wall = puddles_bed_m(puddles, cells[i]) - lowest_m > (double)WALL_M;
        weights[i] = is_wall ? 0 : fmaxf(1 - off_m / POURS_WITHIN_M, 0);
        sum += weights[i];
    }
    for (int32_t i = 0; i < 25 && sum > 0; i++) {
        const int32_t x = cells[i].ix - spill->from.ix, y = cells[i].iy - spill->from.iy;
        spill->deep_m[cell_index(x, y)] +=
            0.001f * litres * weights[i] / sum / (GROUND_CELL_M * GROUND_CELL_M);
    }
    return true;
}

/* m^3/s from one cell to the next: pushed by the drop between their levels, held by the ground */
static float flow(float was_m3ps, float drop_m, float deep_m, float dt_s) {
    if (deep_m < STICKS_M) {
        return 0;
    }
    const float pushed = was_m3ps + dt_s * GRAVITY_MPS2 * deep_m * drop_m;
    const float mps = fabsf(pushed) / (deep_m * GROUND_CELL_M);
    const float holds = GRAVITY_MPS2 * MANNING * MANNING * mps / powf(deep_m, 4.0f / 3);
    return pushed / (1 + dt_s * holds);
}

/* A cell can give no more than it has: the share of its flows out that it can pay. */
static float payable(const Spill *spill, int32_t x, int32_t y, float dt_s) {
    const int32_t i = cell_index(x, y);
    const float out = fmaxf(spill->east_m3ps[i], 0) + fmaxf(spill->north_m3ps[i], 0) +
                      (x > 0 ? fmaxf(-spill->east_m3ps[i - 1], 0) : 0) +
                      (y > 0 ? fmaxf(-spill->north_m3ps[i - N], 0) : 0);
    const float has = spill->deep_m[i] * GROUND_CELL_M * GROUND_CELL_M / dt_s;
    return out > has ? has / out : 1;
}

static void run(Spill *spill, const float *bed_m, float dt_s) {
    float pays[N * N], change[N * N];
    for (int32_t i = 0; i < N * N; i++) {
        const int32_t next[2] = { i % N + 1 < N ? i + 1 : -1, i / N + 1 < N ? i + N : -1 };
        float *flows[2] = { &spill->east_m3ps[i], &spill->north_m3ps[i] };
        for (int32_t k = 0; k < 2; k++) {
            if (next[k] < 0) {
                *flows[k] = 0;
                continue;
            }
            const float here = bed_m[i] + spill->deep_m[i];
            const float there = bed_m[next[k]] + spill->deep_m[next[k]];
            const float deep = fmaxf(here, there) - fmaxf(bed_m[i], bed_m[next[k]]);
            *flows[k] = flow(*flows[k], here - there, deep, dt_s);
        }
    }
    for (int32_t i = 0; i < N * N; i++) {
        pays[i] = payable(spill, i % N, i / N, dt_s);
        change[i] = 0;
    }
    for (int32_t i = 0; i < N * N; i++) {
        const int32_t next[2] = { i + 1, i + N };
        float *flows[2] = { &spill->east_m3ps[i], &spill->north_m3ps[i] };
        for (int32_t k = 0; k < 2; k++) {
            if (*flows[k] == 0) {
                continue;
            }
            *flows[k] *= pays[*flows[k] > 0 ? i : next[k]];
            change[i] -= *flows[k];
            change[next[k]] += *flows[k];
        }
    }
    for (int32_t i = 0; i < N * N; i++) {
        spill->deep_m[i] = clampf(
            spill->deep_m[i] + change[i] * dt_s / (GROUND_CELL_M * GROUND_CELL_M), 0, DEEPEST_M);
    }
}

void spill_step(Spill *spill, Puddles *puddles, float dt_s) {
    if (!spill->runs) {
        return;
    }
    spill->quiet_s += dt_s;
    const GroundRect active = ground_clip(puddles->grid, puddles->grid->active);
    if (spill->quiet_s > STANDS_AFTER_S || spill->from.ix < active.ix0 ||
        spill->from.iy < active.iy0 || spill->from.ix + N > active.ix1 ||
        spill->from.iy + N > active.iy1) {
        spill->runs = false;
        return;
    }
    float bed_m[N * N];
    /* from there on: metres over 0 are too coarse for a float */
    const double base_m = puddles_bed_m(puddles, spill->from);
    for (int32_t i = 0; i < N * N; i++) {
        bed_m[i] = (float)(puddles_bed_m(puddles, cell_at(spill, i)) - base_m);
    }
    run(spill, bed_m, dt_s);
    for (int32_t i = 0; i < N * N; i++) {
        const GroundCell cell = cell_at(spill, i);
        float *deep_m = &spill->deep_m[i];
        const float brim_m = 0.001f * puddles_holds_mm(puddles, cell);
        *deep_m -= fmaxf(*deep_m - brim_m, 0) * dt_s / RUNS_OFF_S;
        if (*deep_m > 0) {
            puddles->water[ground_index(puddles->grid, cell.ix, cell.iy)] =
                (uint16_t)(PUDDLES_SKIN + *deep_m * UNITS_PER_M);
        }
    }
}

uint32_t spill_hash(uint32_t hash, const Spill *spill) {
    return spill->runs ? fnv1a_bytes(hash, spill->deep_m, sizeof spill->deep_m) : hash;
}
