/* wind: the horizontal air velocity around the hero, one field that everything outdoors reads.
 * It is the wind at 10 m over open grass, on a grid that reaches 57 m around the hero, made of
 *   - a mean that follows the weather, or is held (wind_set_mean),
 *   - gusts with the spectrum of real wind, a pattern that drifts with the mean, and
 *   - now and then a gust front: a line across the wind that overtakes the pattern.
 * wind_step works the whole grid out once; after it every question in the same step reads the
 * same values. To sample the wind:
 *   a point     vec2_scale(wind_at_ref(wind, x, y), wind_height_factor(height, roughness))
 *   many points on one height: take the factor once, it costs a logarithm
 *   a row       wind_row(wind, (WindRow){ x0, y, dx, count, factor }, u, v)
 * Vectors point where the air goes. */
#ifndef WIND_H
#define WIND_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "rng.h"
#include "vec.h"

#define WIND_CELL_M 1.5f
#define WIND_NODES 80 /* per side */
#define WIND_REF_HEIGHT_M 10.0f
#define WIND_FRONTS_MAX 4
#define WIND_HARD_GUST 1.3f /* speed_up of one that shows itself in everything */

/* the height at which the mean wind reaches zero, for wind_height_factor */
#define WIND_ROUGHNESS_SHORT_GRASS_M 0.03f
#define WIND_ROUGHNESS_TALL_GRASS_M 0.1f

#define GUST_NODES 88 /* per side: the grid, 3 for the interpolation, up to a multiple of 8 */

/* The gust pattern in the frame of the drifting air, where it stands still. Node (ix, iy) is
 * WIND_CELL_M * (ix, iy) from the air's own origin. Values are fractions of the mean speed. */
typedef struct {
    int32_t first_ix, first_iy;
    float along[GUST_NODES * GUST_NODES], across[GUST_NODES * GUST_NODES];
} GustPattern;

typedef struct {
    Vec2 edge_m;    /* a point on the leading edge, which is a straight line across `heading` */
    Vec2 heading;   /* unit: the way it moves and pushes */
    float width_m;  /* from the leading edge back to where it has passed */
    float speed_up; /* at its strongest, as a fraction of the mean speed */
} GustFront;

typedef struct {
    uint32_t seed;
    Rng rng; /* the fronts' widths, strengths and spacing */
    Vec2 mean_mps;
    bool mean_is_held;
    double drift_x_m, drift_y_m; /* how far the air has moved; double: it grows for hours */
    Vec2 centre_m;
    float next_front_in_m; /* front travel left until the next one appears upwind */
    int32_t front_count;
    GustFront fronts[WIND_FRONTS_MAX];
    GustPattern gusts;
    int32_t first_ix, first_iy; /* node 0 of the grid */
    /* m/s, east and north: the control values of a B-spline, NOT the wind at the nodes; read them
     * through wind_at_ref and wind_row only */
    float spline_u[WIND_NODES * WIND_NODES], spline_v[WIND_NODES * WIND_NODES];
} WindField;

typedef struct { /* sample i is at (x0_m + i * dx_m, y_m) */
    float x0_m, y_m, dx_m;
    int32_t count;
    float height_factor; /* wind_height_factor of the row's height */
} WindRow;

/* centre_m: where the grid is centred; weather_mps: the mean at 10 m that the weather asks for */
void wind_init(WindField *wind, uint32_t seed, Vec2 centre_m, Vec2 weather_mps);
void wind_step(WindField *wind, Vec2 centre_m, Vec2 weather_mps, float dt_s);
/* holds the mean at this velocity at 10 m from now on, until wind_follow_weather */
void wind_set_mean(WindField *wind, Vec2 mean_mps);
/* a strong short front that comes so far upwind of the middle of the grid; not in a calm */
void wind_send_front(WindField *wind, float upwind_m, float speed_up);
void wind_follow_weather(WindField *wind); /* the mean goes back to the weather */
uint32_t wind_hash(const WindField *wind);

/* wind_at_ref times height_factor at every sample of the row */
void wind_row(const WindField *wind, WindRow row, float *restrict out_u, float *restrict out_v);

/* The share of the 10 m wind that blows at height_m over ground of this roughness, by the log
 * law: 1 at 10 m, 0 from roughness_m down. Over a canopy (tall grass, a grove) heights count from
 * 0.67 of its height, where the wind sees its floor. */
static inline float wind_height_factor(float height_m, float roughness_m) {
    if (height_m <= roughness_m) {
        return 0;
    }
    return logf(height_m / roughness_m) / logf(WIND_REF_HEIGHT_M / roughness_m);
}

/* A coordinate in cells from the grid's first node, split into a node and the way to the next.
 * Kept one node inside the grid, for the spline; beyond that the edge goes on. */
typedef struct {
    int32_t node;
    float fraction;
} WindCoord;

static inline WindCoord wind_coord_of(float cells) {
    cells = clampf(cells, 1, WIND_NODES - 2);
    int32_t node = (int32_t)cells;
    node = node < WIND_NODES - 3 ? node : WIND_NODES - 3;
    return (WindCoord){ node, cells - (float)node };
}

static inline WindCoord wind_coord(float position_m, int32_t first_node) {
    return wind_coord_of(position_m * (1 / WIND_CELL_M) - (float)first_node);
}

/* Four floats at a time: a gcc vector, which needs no flag and no particular CPU.
 * PERF: wind_at_ref with plain 4 x 4 loops takes 20 ns a point, like this 11 (make bench,
 * 2026-12-23) */
typedef float WindFour __attribute__((vector_size(16)));

static inline WindFour wind_load_four(const float *at) {
    WindFour four;
    memcpy(&four, at, sizeof four);
    return four;
}

/* The uniform cubic B-spline: the weights of the nodes node - 1 .. node + 2. Between nodes it
 * passes nearly as much of the fast gusts as on them; a straight line loses half of them there
 * and so prints the grid on whatever they shake. */
static inline WindFour wind_spline_weights(float t) {
    const WindFour at0 = { 1 / 6.0f, 4 / 6.0f, 1 / 6.0f, 0 }, at1 = { -0.5f, 0, 0.5f, 0 };
    const WindFour at2 = { 0.5f, -1, 0.5f, 0 }, at3 = { -1 / 6.0f, 0.5f, -0.5f, 1 / 6.0f };
    return at0 + t * (at1 + t * (at2 + t * at3));
}

static inline float wind_spline_read(const float *corner, WindFour over_cols, WindFour over_rows) {
    WindFour sum = (over_rows[0] * wind_load_four(corner) +
                    over_rows[1] * wind_load_four(corner + WIND_NODES) +
                    over_rows[2] * wind_load_four(corner + 2 * WIND_NODES) +
                    over_rows[3] * wind_load_four(corner + 3 * WIND_NODES)) *
                   over_cols;
    return (sum[0] + sum[1]) + (sum[2] + sum[3]);
}

/* m/s at 10 m height */
static inline Vec2 wind_at_ref(const WindField *wind, float x_m, float y_m) {
    WindCoord x = wind_coord(x_m, wind->first_ix), y = wind_coord(y_m, wind->first_iy);
    WindFour over_cols = wind_spline_weights(x.fraction);
    WindFour over_rows = wind_spline_weights(y.fraction);
    int32_t corner = x.node - 1 + (y.node - 1) * WIND_NODES;
    return (Vec2){ wind_spline_read(wind->spline_u + corner, over_cols, over_rows),
                   wind_spline_read(wind->spline_v + corner, over_cols, over_rows) };
}
#endif
