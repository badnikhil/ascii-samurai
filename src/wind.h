/* wind: the horizontal air velocity around the hero, one field that everything outdoors reads.
 * It is the wind at 10 m over open grass, on a 2 m grid 126 m wide that follows the hero, made of
 *   - a mean that turns and freshens slowly by itself, or is held (wind_set_mean),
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

#include "rng.h"
#include "vec.h"

#define WIND_CELL_M 2.0f
#define WIND_NODES 64 /* per side */
#define WIND_REF_HEIGHT_M 10.0f
#define WIND_FRONTS_MAX 4

/* the height at which the mean wind reaches zero, for wind_height_factor */
#define WIND_ROUGHNESS_SHORT_GRASS_M 0.03f
#define WIND_ROUGHNESS_TALL_GRASS_M 0.1f
#define WIND_ROUGHNESS_FOREST_EDGE_M 0.5f

#define GUST_NODES 72 /* per side: the grid, 4 for the interpolation, up to a multiple of 8 */

typedef struct {
    uint32_t seed;  /* of the wind's own random stream */
    bool hold_mean; /* true: the mean stays at held_mean_mps; false: it follows the weather */
    Vec2 held_mean_mps;
} WindConfig;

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
    int32_t first_ix, first_iy;                                   /* node 0 of the grid */
    float u[WIND_NODES * WIND_NODES], v[WIND_NODES * WIND_NODES]; /* m/s: east, north */
} WindField;

typedef struct { /* sample i is at (x0_m + i * dx_m, y_m) */
    float x0_m, y_m, dx_m;
    int32_t count;
    float height_factor; /* wind_height_factor of the row's height */
} WindRow;

/* centre_m: where the grid is centred; calendar_day: clock_calendar_day, for the weather */
void wind_init(WindField *wind, const WindConfig *config, Vec2 centre_m, double calendar_day);
void wind_step(WindField *wind, Vec2 centre_m, double calendar_day, float dt_s);
/* holds the mean at this velocity at 10 m from now on, until wind_follow_weather */
void wind_set_mean(WindField *wind, Vec2 mean_mps);
void wind_follow_weather(WindField *wind); /* the mean goes back to changing by itself */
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
 * Beyond the grid its edge goes on. */
typedef struct {
    int32_t node;
    float fraction;
} WindCoord;

static inline WindCoord wind_coord_of(float cells) {
    cells = clampf(cells, 0, WIND_NODES - 1);
    int32_t node = (int32_t)cells;
    node = node < WIND_NODES - 2 ? node : WIND_NODES - 2;
    return (WindCoord){ node, cells - (float)node };
}

static inline WindCoord wind_coord(float position_m, int32_t first_node) {
    return wind_coord_of(position_m * (1 / WIND_CELL_M) - (float)first_node);
}

/* m/s at 10 m height, linear between the nodes */
static inline Vec2 wind_at_ref(const WindField *wind, float x_m, float y_m) {
    WindCoord x = wind_coord(x_m, wind->first_ix), y = wind_coord(y_m, wind->first_iy);
    int32_t south = x.node + y.node * WIND_NODES, north = south + WIND_NODES;
    const float *u = wind->u, *v = wind->v;
    return (Vec2){ lerpf(lerpf(u[south], u[south + 1], x.fraction),
                         lerpf(u[north], u[north + 1], x.fraction), y.fraction),
                   lerpf(lerpf(v[south], v[south + 1], x.fraction),
                         lerpf(v[north], v[north + 1], x.fraction), y.fraction) };
}
#endif
