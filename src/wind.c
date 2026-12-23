#include "wind.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "fnv.h"
#include "noise.h"

/* The gust noise, smallest octave first. The amplitudes are fractions of the mean speed, fitted
 * so that at 10 m over open grass a fixed point sees the spectra of Kaimal et al. (1972),
 * f S / u*^2 = 105 n / (1 + 33 n)^(5/3) along the wind and 17 n / (1 + 9.5 n)^(5/3) across it,
 * n = f z / U, down to waves of 4 m, the shortest a 2 m grid holds; and so that the standard
 * deviation is 1 / ln(z / z0) = 0.172 of the mean along the wind (2.4 friction velocities) and
 * 0.134 across it (1.9). The fronts below are part of the first of these: they put twice the
 * spectrum into waves of 40 to 100 m, so the octaves there are weak along the wind. Whoever
 * changes the fronts fits these again. */
typedef struct {
    float along, across;
} OctaveAmplitude;

static const OctaveAmplitude GUST_OCTAVE[] = {
    { 0.23f, 0.30f }, { 0.21f, 0.19f }, { 0.17f, 0.22f }, { 0.20f, 0.27f }, { 0.20f, 0.29f },
    { 0.20f, 0.26f }, { 0.22f, 0.28f }, { 0.48f, 0.30f }, { 0.48f, 0.30f },
};
#define GUST_OCTAVES ((int32_t)(sizeof GUST_OCTAVE / sizeof GUST_OCTAVE[0]))
/* an octave is strongest at a wavelength of two lattice cells: 3.2 m to 820 m */
#define GUST_SMALLEST_LATTICE_M 1.6f
#define NOISE_MEAN 0.5f
#define ACROSS_SEED_SALT 0x5bd1e995u /* the two components share no octave */

/* Fronts. Their spacing is a distance, so that they add the same share to the mean and to the
 * variance at any wind speed: 192 to 576 m go by in 20 to 60 s at 8 m/s. */
#define FRONT_SPEED 1.2f /* times the mean wind */
#define FRONT_GAP_MIN_M 192.0f
#define FRONT_GAP_MAX_M 576.0f
#define FRONT_WIDTH_MIN_M 20.0f
#define FRONT_WIDTH_MAX_M 60.0f
#define FRONT_SPEED_UP_MIN 0.3f /* strength goes with the square of a uniform draw */
#define FRONT_SPEED_UP_MAX 0.8f
#define FRONT_RISE 0.25f /* of the width: gusts come fast and leave slowly */
#define FADE_MEAN 0.5f   /* of noise_fade over 0..1 */

/* The weather: each component of the mean is slow noise, so the direction wanders all the way
 * round and the speed has close to a Rayleigh distribution, as measured winds do. */
#define WEATHER_LATTICES_PER_DAY 2.0f /* calendar: changes over 12 hours, 12 minutes of play */
#define WEATHER_OCTAVES 3
#define WEATHER_EAST_LANE 0.0f
#define WEATHER_NORTH_LANE 1000.0f
#define WEATHER_MPS_PER_NOISE 38.0f
#define WEATHER_LAG_S 20.0f /* real: a calendar jump turns into a change over some seconds */
static const Vec2 WEATHER_PATH = { 0.8f, 0.6f }; /* aslant, so it never runs along the lattice */

/* PERF: built twice, the loader takes the AVX2 copy where the CPU has it; the bits are the same.
 * Without: wind_step 0.0128 ms instead of 0.0101, wind_init 0.634 instead of 0.231. gcc -O2 only
 * vectorises loops of a constant length, hence the fixed node counts and ROW_BLOCK. */
#define WIND_CLONES __attribute__((target_clones("avx2", "default")))
#define ROW_BLOCK 8

typedef struct { /* one row or column of the pattern: where its nodes are and their gusts */
    float x_m[GUST_NODES], y_m[GUST_NODES];
    float along[GUST_NODES], across[GUST_NODES];
} GustLine;

typedef struct { /* samples first..end-1 of a row, on which the wind is start + i * rise */
    int32_t first, end;
    float start, rise;
} RowRun;

typedef struct { /* a cubic (Catmull-Rom) read between nodes: four neighbours, one weight each */
    int32_t node;
    float weight[4];
} CubicRead;

static void update(WindField *wind);
static Vec2 weather_mean(uint32_t seed, double calendar_day);

static float front_share_of_mean(void);

static void scroll_gusts(GustPattern *gusts, uint32_t seed, int32_t first_ix, int32_t first_iy);
static void move_kept_nodes(float *values, int32_t shift_cols, int32_t shift_rows);
static void fill_gust_row(GustPattern *gusts, uint32_t seed, int32_t row);
static void fill_gust_col(GustPattern *gusts, uint32_t seed, int32_t col);
static void add_octaves(GustLine *line, uint32_t seed);
static void add_octave(GustLine *line, int32_t octave, uint32_t seed);

static void step_fronts(WindField *wind, Vec2 centre_step_m, float dt_s);
static void spawn_front(WindField *wind, Vec2 heading);
static bool front_is_gone(const WindField *wind, const GustFront *front);

static CubicRead cubic_read(double cells);
static void compose_row(WindField *wind, int32_t row, CubicRead x, CubicRead y);
static void read_gust_row(const float *nodes, CubicRead x, CubicRead y, float *restrict out);
static void add_front_to_row(WindField *wind, int32_t row, const GustFront *front);

static int32_t samples_before(float samples, int32_t count);
static inline void write_run(RowRun run, int32_t count, float *restrict out);

void wind_init(WindField *wind, const WindConfig *config, Vec2 centre_m, double calendar_day) {
    memset(wind, 0, sizeof *wind);
    wind->seed = config->seed;
    rng_seed(&wind->rng, config->seed);
    wind->mean_is_held = config->hold_mean;
    wind->mean_mps =
        config->hold_mean ? config->held_mean_mps : weather_mean(config->seed, calendar_day);
    wind->centre_m = centre_m;
    wind->gusts.first_ix = INT32_MIN / 2; /* far from any grid: the first update fills it all */
    update(wind);
}

void wind_step(WindField *wind, Vec2 centre_m, double calendar_day, float dt_s) {
    if (!wind->mean_is_held) {
        Vec2 target = weather_mean(wind->seed, calendar_day);
        wind->mean_mps = vec2_lerp(wind->mean_mps, target, dt_s / WEATHER_LAG_S);
    }
    wind->drift_x_m += (double)wind->mean_mps.x * (double)dt_s;
    wind->drift_y_m += (double)wind->mean_mps.y * (double)dt_s;
    Vec2 centre_step_m = vec2_sub(centre_m, wind->centre_m);
    wind->centre_m = centre_m;
    step_fronts(wind, centre_step_m, dt_s);
    update(wind);
}

void wind_set_mean(WindField *wind, Vec2 mean_mps) {
    wind->mean_mps = mean_mps;
    wind->mean_is_held = true;
}

void wind_follow_weather(WindField *wind) {
    wind->mean_is_held = false;
}

uint32_t wind_hash(const WindField *wind) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &wind->seed, sizeof wind->seed);
    hash = fnv1a_bytes(hash, &wind->rng.state, sizeof wind->rng.state);
    hash = fnv1a_bytes(hash, &wind->mean_mps, sizeof wind->mean_mps);
    hash = fnv1a_bytes(hash, &wind->mean_is_held, sizeof wind->mean_is_held);
    hash = fnv1a_bytes(hash, &wind->drift_x_m, sizeof wind->drift_x_m);
    hash = fnv1a_bytes(hash, &wind->drift_y_m, sizeof wind->drift_y_m);
    hash = fnv1a_bytes(hash, &wind->centre_m, sizeof wind->centre_m);
    hash = fnv1a_bytes(hash, &wind->next_front_in_m, sizeof wind->next_front_in_m);
    hash = fnv1a_bytes(hash, &wind->front_count, sizeof wind->front_count);
    /* a GustFront is six floats without padding */
    return fnv1a_bytes(hash, wind->fronts, (size_t)wind->front_count * sizeof(GustFront));
}

/* the grid for the present centre, drift, mean and fronts */
static void update(WindField *wind) {
    wind->first_ix = floor_to_i32(wind->centre_m.x / WIND_CELL_M + 0.5f) - WIND_NODES / 2;
    wind->first_iy = floor_to_i32(wind->centre_m.y / WIND_CELL_M + 0.5f) - WIND_NODES / 2;
    CubicRead x = cubic_read((double)wind->first_ix - wind->drift_x_m / (double)WIND_CELL_M);
    CubicRead y = cubic_read((double)wind->first_iy - wind->drift_y_m / (double)WIND_CELL_M);
    scroll_gusts(&wind->gusts, wind->seed, x.node, y.node);
    for (int32_t row = 0; row < WIND_NODES; row++) {
        compose_row(wind, row, x, y);
        for (int32_t i = 0; i < wind->front_count; i++) {
            add_front_to_row(wind, row, &wind->fronts[i]);
        }
    }
}

static Vec2 weather_mean(uint32_t seed, double calendar_day) {
    float t = (float)(calendar_day * (double)WEATHER_LATTICES_PER_DAY);
    float x = t * WEATHER_PATH.x, y = t * WEATHER_PATH.y;
    float east = fbm2(x, y + WEATHER_EAST_LANE, seed, WEATHER_OCTAVES);
    float north = fbm2(x, y + WEATHER_NORTH_LANE, seed, WEATHER_OCTAVES);
    return (Vec2){ (east - NOISE_MEAN) * WEATHER_MPS_PER_NOISE,
                   (north - NOISE_MEAN) * WEATHER_MPS_PER_NOISE };
}

/* What the fronts add to the time mean at a point, per unit of mean speed: the calm between them
 * is lower by this much, so that the mean stays what was asked for. */
static float front_share_of_mean(void) {
    const float speed_up = FRONT_SPEED_UP_MIN + (FRONT_SPEED_UP_MAX - FRONT_SPEED_UP_MIN) / 3;
    const float width_m = (FRONT_WIDTH_MIN_M + FRONT_WIDTH_MAX_M) / 2;
    const float gap_m = (FRONT_GAP_MIN_M + FRONT_GAP_MAX_M) / 2;
    return speed_up * FADE_MEAN * width_m / gap_m;
}

/* Keeps the nodes the pattern and its new place have in common and works out the others: one row
 * or column for every 2 m the air moves against the grid.
 * PERF: this is what makes nine octaves affordable: the whole pattern takes 0.231 ms (make bench,
 * wind_init), the step that only scrolls it 0.010 ms, 2026-12-23. */
static void scroll_gusts(GustPattern *gusts, uint32_t seed, int32_t first_ix, int32_t first_iy) {
    int64_t cols = (int64_t)first_ix - gusts->first_ix, rows = (int64_t)first_iy - gusts->first_iy;
    gusts->first_ix = first_ix;
    gusts->first_iy = first_iy;
    bool nothing_kept = llabs(cols) >= GUST_NODES || llabs(rows) >= GUST_NODES;
    int32_t shift_cols = nothing_kept ? 0 : (int32_t)cols;
    int32_t shift_rows = nothing_kept ? GUST_NODES : (int32_t)rows;
    if (!nothing_kept && (shift_cols != 0 || shift_rows != 0)) {
        move_kept_nodes(gusts->along, shift_cols, shift_rows);
        move_kept_nodes(gusts->across, shift_cols, shift_rows);
    }
    for (int32_t i = 0; i < abs(shift_rows); i++) {
        fill_gust_row(gusts, seed, shift_rows > 0 ? GUST_NODES - 1 - i : i);
    }
    for (int32_t i = 0; i < abs(shift_cols); i++) {
        fill_gust_col(gusts, seed, shift_cols > 0 ? GUST_NODES - 1 - i : i);
    }
}

/* value (col, row) becomes what was at (col + shift_cols, row + shift_rows); one memmove over the
 * array, whose nodes that come from outside hold junk until they are filled */
static void move_kept_nodes(float *values, int32_t shift_cols, int32_t shift_rows) {
    int32_t shift = shift_cols + shift_rows * GUST_NODES;
    size_t kept = (size_t)(GUST_NODES * GUST_NODES - (shift < 0 ? -shift : shift));
    memmove(values + (shift < 0 ? -shift : 0), values + (shift > 0 ? shift : 0),
            kept * sizeof *values);
}

static void fill_gust_row(GustPattern *gusts, uint32_t seed, int32_t row) {
    GustLine line = { 0 };
    for (int32_t col = 0; col < GUST_NODES; col++) {
        line.x_m[col] = (float)(gusts->first_ix + col) * WIND_CELL_M;
        line.y_m[col] = (float)(gusts->first_iy + row) * WIND_CELL_M;
    }
    add_octaves(&line, seed);
    memcpy(gusts->along + row * GUST_NODES, line.along, sizeof line.along);
    memcpy(gusts->across + row * GUST_NODES, line.across, sizeof line.across);
}

static void fill_gust_col(GustPattern *gusts, uint32_t seed, int32_t col) {
    GustLine line = { 0 };
    for (int32_t row = 0; row < GUST_NODES; row++) {
        line.x_m[row] = (float)(gusts->first_ix + col) * WIND_CELL_M;
        line.y_m[row] = (float)(gusts->first_iy + row) * WIND_CELL_M;
    }
    add_octaves(&line, seed);
    for (int32_t row = 0; row < GUST_NODES; row++) {
        gusts->along[col + row * GUST_NODES] = line.along[row];
        gusts->across[col + row * GUST_NODES] = line.across[row];
    }
}

/* The sum depends on the place and the seed alone, so a node has the same bits whether the pattern
 * was scrolled there or filled there. */
static void add_octaves(GustLine *line, uint32_t seed) {
    for (int32_t octave = 0; octave < GUST_OCTAVES; octave++) {
        add_octave(line, octave, seed);
    }
}

WIND_CLONES static void add_octave(GustLine *restrict line, int32_t octave, uint32_t seed) {
    const float per_m = 1 / (GUST_SMALLEST_LATTICE_M * (float)(1 << octave));
    const float shift_x = (float)octave * FBM_OCTAVE_SHIFT_X;
    const float shift_y = (float)octave * FBM_OCTAVE_SHIFT_Y;
    const OctaveAmplitude amplitude = GUST_OCTAVE[octave];
    const uint32_t along_seed = seed + (uint32_t)octave * FBM_OCTAVE_SEED_STEP;
    const uint32_t across_seed = along_seed ^ ACROSS_SEED_SALT;
    for (int32_t i = 0; i < GUST_NODES; i++) {
        float x = line->x_m[i] * per_m + shift_x, y = line->y_m[i] * per_m + shift_y;
        line->along[i] += amplitude.along * (noise2(x, y, along_seed) - NOISE_MEAN);
        line->across[i] += amplitude.across * (noise2(x, y, across_seed) - NOISE_MEAN);
    }
}

/* A front keeps the heading it was born with; as the wind turns away from it, it slows and
 * fades, and it is dropped once the wind no longer pushes it. */
static void step_fronts(WindField *wind, Vec2 centre_step_m, float dt_s) {
    int32_t kept = 0;
    for (int32_t i = 0; i < wind->front_count; i++) {
        GustFront front = wind->fronts[i];
        float speed_mps = FRONT_SPEED * vec2_dot(wind->mean_mps, front.heading);
        front.edge_m = vec2_add(front.edge_m, vec2_scale(front.heading, speed_mps * dt_s));
        if (speed_mps > 0 && !front_is_gone(wind, &front)) {
            wind->fronts[kept++] = front;
        }
    }
    wind->front_count = kept;
    Vec2 heading = vec2_norm(wind->mean_mps);
    float travel_m = FRONT_SPEED * vec2_len(wind->mean_mps) * dt_s;
    /* against the grid: a hero who runs along with the fronts meets fewer of them */
    wind->next_front_in_m -= fmaxf(travel_m - vec2_dot(centre_step_m, heading), 0);
    if (wind->next_front_in_m <= 0 && travel_m > 0) {
        spawn_front(wind, heading);
    }
}

/* the grid's half diagonal: every node is nearer to the centre than this */
static float grid_reach_m(void) {
    return WIND_NODES / 2 * WIND_CELL_M * 1.4142136f;
}

/* just upwind of the grid; with no room for it, it is left out */
static void spawn_front(WindField *wind, Vec2 heading) {
    wind->next_front_in_m = rng_range(&wind->rng, FRONT_GAP_MIN_M, FRONT_GAP_MAX_M);
    float width_m = rng_range(&wind->rng, FRONT_WIDTH_MIN_M, FRONT_WIDTH_MAX_M);
    float draw = rng_unit(&wind->rng);
    float speed_up = lerpf(FRONT_SPEED_UP_MIN, FRONT_SPEED_UP_MAX, draw * draw);
    if (wind->front_count == WIND_FRONTS_MAX) {
        return;
    }
    Vec2 edge_m = vec2_sub(wind->centre_m, vec2_scale(heading, grid_reach_m()));
    wind->fronts[wind->front_count++] = (GustFront){ edge_m, heading, width_m, speed_up };
}

static bool front_is_gone(const WindField *wind, const GustFront *front) {
    float ahead_m = vec2_dot(vec2_sub(front->edge_m, wind->centre_m), front->heading);
    return ahead_m - front->width_m > grid_reach_m();
}

/* A linear read would flatten the smallest gusts by a third whenever the pattern is half way
 * between nodes and make them pulse; the cubic one takes a fifth at worst. */
static CubicRead cubic_read(double cells) {
    double node = floor(cells);
    float t = (float)(cells - node), t2 = t * t, t3 = t2 * t;
    return (CubicRead){ (int32_t)node - 1,
                        { 0.5f * (-t3 + 2 * t2 - t), 0.5f * (3 * t3 - 5 * t2 + 2),
                          0.5f * (-3 * t3 + 4 * t2 + t), 0.5f * (t3 - t2) } };
}

/* the mean and the gusts, turned from along and across the wind to east and north */
WIND_CLONES static void compose_row(WindField *wind, int32_t row, CubicRead x, CubicRead y) {
    float along[WIND_NODES], across[WIND_NODES];
    read_gust_row(wind->gusts.along + row * GUST_NODES, x, y, along);
    read_gust_row(wind->gusts.across + row * GUST_NODES, x, y, across);
    const Vec2 mean = wind->mean_mps;
    const float between_fronts = 1 - front_share_of_mean();
    float *restrict u = wind->u + row * WIND_NODES, *restrict v = wind->v + row * WIND_NODES;
    for (int32_t col = 0; col < WIND_NODES; col++) {
        u[col] = mean.x * (between_fronts + along[col]) - mean.y * across[col];
        v[col] = mean.y * (between_fronts + along[col]) + mean.x * across[col];
    }
}

/* `nodes` is the pattern's row that lines up with the grid row; the same four weights serve every
 * node, because the pattern and the grid have the same spacing */
WIND_CLONES static void read_gust_row(const float *nodes, CubicRead x, CubicRead y,
                                      float *restrict out) {
    const float *south = nodes, *below = south + GUST_NODES, *above = below + GUST_NODES,
                *north = above + GUST_NODES;
    float line[GUST_NODES];
    for (int32_t col = 0; col < GUST_NODES; col++) {
        line[col] = y.weight[0] * south[col] + y.weight[1] * below[col] + y.weight[2] * above[col] +
                    y.weight[3] * north[col];
    }
    for (int32_t col = 0; col < WIND_NODES; col++) {
        out[col] = x.weight[0] * line[col] + x.weight[1] * line[col + 1] +
                   x.weight[2] * line[col + 2] + x.weight[3] * line[col + 3];
    }
}

WIND_CLONES static void add_front_to_row(WindField *wind, int32_t row, const GustFront *front) {
    Vec2 first_m = { (float)wind->first_ix * WIND_CELL_M,
                     (float)(wind->first_iy + row) * WIND_CELL_M };
    float per_width = 1 / front->width_m;
    float behind = vec2_dot(vec2_sub(front->edge_m, first_m), front->heading) * per_width;
    float behind_per_col = -front->heading.x * WIND_CELL_M * per_width;
    float push_mps = vec2_dot(wind->mean_mps, front->heading) * front->speed_up;
    Vec2 push = vec2_scale(front->heading, push_mps);
    float *restrict u = wind->u + row * WIND_NODES, *restrict v = wind->v + row * WIND_NODES;
    for (int32_t col = 0; col < WIND_NODES; col++) {
        float at = behind + (float)col * behind_per_col; /* 0 at the edge, 1 where it has passed */
        float rise = noise_fade(clampf(at * (1 / FRONT_RISE), 0, 1));
        float fall = noise_fade(clampf((1 - at) * (1 / (1 - FRONT_RISE)), 0, 1));
        u[col] += push.x * rise * fall;
        v[col] += push.y * rise * fall;
    }
}

/* The grid is first read along y into one line of nodes. Between two nodes the wind is a straight
 * line, so the row is written in runs, one per grid cell; beyond the grid its edge goes on.
 * PERF: with a read of its own for every sample, 256 x 192 ground cells took 0.137 ms; in runs
 * 0.037 ms (make bench, wind_row, 2026-12-23). */
WIND_CLONES void wind_row(const WindField *wind, WindRow row, float *restrict out_u,
                          float *restrict out_v) {
    assert(row.dx_m > 0);
    WindCoord y = wind_coord(row.y_m, wind->first_iy);
    const float *u = wind->u + y.node * WIND_NODES, *v = wind->v + y.node * WIND_NODES;
    float line_u[WIND_NODES], line_v[WIND_NODES];
    for (int32_t col = 0; col < WIND_NODES; col++) {
        line_u[col] = lerpf(u[col], u[col + WIND_NODES], y.fraction) * row.height_factor;
        line_v[col] = lerpf(v[col], v[col + WIND_NODES], y.fraction) * row.height_factor;
    }
    const int32_t last = WIND_NODES - 1;
    const float cells0 = row.x0_m * (1 / WIND_CELL_M) - (float)wind->first_ix;
    const float cells_per_sample = row.dx_m * (1 / WIND_CELL_M);
    const float samples_per_cell = 1 / cells_per_sample;
    int32_t first = samples_before(-cells0 * samples_per_cell, row.count);
    write_run((RowRun){ 0, first, line_u[0], 0 }, row.count, out_u);
    write_run((RowRun){ 0, first, line_v[0], 0 }, row.count, out_v);
    for (int32_t node = wind_coord_of(cells0).node; node < last && first < row.count; node++) {
        float from_node = cells0 - (float)node;
        int32_t end = samples_before((1 - from_node) * samples_per_cell, row.count);
        float rise_u = line_u[node + 1] - line_u[node], rise_v = line_v[node + 1] - line_v[node];
        RowRun run_u = { first, end, line_u[node] + from_node * rise_u, rise_u * cells_per_sample };
        RowRun run_v = { first, end, line_v[node] + from_node * rise_v, rise_v * cells_per_sample };
        write_run(run_u, row.count, out_u);
        write_run(run_v, row.count, out_v);
        first = end;
    }
    write_run((RowRun){ first, row.count, line_u[last], 0 }, row.count, out_u);
    write_run((RowRun){ first, row.count, line_v[last], 0 }, row.count, out_v);
}

/* how many of the samples 0, 1, 2 ... are smaller than `samples`, at most `count` */
static int32_t samples_before(float samples, int32_t count) {
    if (samples <= 0) {
        return 0;
    }
    return samples < (float)count ? -floor_to_i32(-samples) : count;
}

/* Whole blocks while they fit in the row: the next run writes over what goes beyond this one. */
static inline void write_run(RowRun run, int32_t count, float *restrict out) {
    int32_t i = run.first;
    for (; i < run.end && i + ROW_BLOCK <= count; i += ROW_BLOCK) {
        for (int32_t k = 0; k < ROW_BLOCK; k++) {
            out[i + k] = run.start + (float)(i + k) * run.rise;
        }
    }
    for (; i < run.end; i++) {
        out[i] = run.start + (float)i * run.rise;
    }
}
