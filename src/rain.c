#include "rain.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "clock.h"
#include "fnv.h"
#include "noise.h"
#include "physics_constants.h"

/* Marshall and Palmer 1948: N(D) = N0 exp(-L D), L = 4.1 R^-0.21 per mm */
#define SLOPE_AT_1_MM_H 4.1f
#define SLOPE_POWER -0.21f
/* Atlas, Srivastava and Sekhon 1973: v = 9.65 - 10.3 exp(-0.6 D), D in mm */
#define FALL_MOST_MPS 9.65f
#define FALL_LESS_MPS 10.3f
#define FALL_PER_MM 0.6f
#define MM_H_PER_MM3_M2_S 3.6e-3f /* 1 mm3 on a m2 each second */
#define MEDIAN_VOLUME 3.67f       /* times 1 / L: half the water falls in larger drops */
/* a crown on a wet surface: We Oh^-0.4 > 2100 (Cossali, Coghe and Marengo 1997) */
#define CROWN_LEAST 2100.0f
#define WATER_VISCOSITY_PAS 1.0e-3f
#define M_PER_MM 1e-3f

#define FALLING_MAX (RAIN_DROPS_MAX - 256) /* the rest are drips */
#define FILL_S 2.5f   /* so long it takes until the first drops of a new rain are all there */
#define BLOWN_EVERY 4 /* steps: a drop asks for the wind that often */
/* By eye: a drop in a wind w that is r times its speed of fall would lean by r. In a view from
 * above rain lies flat then, and in a storm that blows away from the eye it climbs the picture. So
 * it leans by LEAN_MOST r / sqrt(r^2 + LEAN_HALFWAY^2): on the screen of the usual camera about 10
 * degrees in 2.5 m/s, 25 in 9 m/s, and under 40 in any wind from any side. */
#define LEAN_MOST 0.38f
#define LEAN_HALFWAY 1.65f
#define WIND_LEVEL_M 0.5f /* between two heights of the table of the wind */
#define WIND_LEVELS 28
/* the curtains by eye */
#define CURTAIN_M 7.0f /* from one to the next, about twice that */
#define CURTAIN_PER_NOISE 3.6f
#define CURTAIN_THINNEST 0.12f
#define CURTAIN_THICKEST 1.9f
#define CURTAIN_TRIES 6
#define SIDE_M 0.4f /* a drop so far below the top of something has hit its side */
#define COLLIDERS_NEAR_MAX 512
#define NOTHING_M -1e9f
#define COVER_THINNEST_M (FALL_MOST_MPS / SIM_HZ) /* or a drop is through it in one step */
#define DRIP_MM 5.0f /* what hangs on an edge falls when it is so large */
#define DRIP_BEGINS_MPS 0.3f
#define DRIP_MM3 (DRIP_MM * DRIP_MM * DRIP_MM) /* as held_mm3 */
#define LEAVES_DRIP_S 40.0f /* a crown has lost two thirds of its water after so long; by eye */

typedef struct {
    int32_t ix0, iy0, ix1, iy1; /* cells of the world, the last ones not included */
} CellRange;

static float falling_mm_h(const Atmosphere *air);
static int32_t drops_wanted(float rate_mm_h);
static void move_box(Rain *rain, const RainAround *around);
static void map_cells(Rain *rain, const RainAround *around, CellRange cells);
static void map_collider(Rain *rain, const Shape *shape, CellRange cells);
static void map_cover(Rain *rain, const RainCover *cover, CellRange cells);
static CellRange cells_under(Vec2 at, Vec2 half_m, CellRange within);
static Vec2 cell_middle(int32_t ix, int32_t iy);
static int32_t cell_index(int32_t ix, int32_t iy);
static int32_t cell_at(float x_m, float y_m);
static void blow(Rain *rain, const WindField *wind, float dt_s);
static Vec2 blown_along(Vec2 wind_mps, float fall_mps);
static void wind_levels(float out_factor[WIND_LEVELS]);
static int32_t level_of(const Rain *rain, float z_m);
static void fall(Rain *rain, float dt_s);
static void wrap_and_land(Rain *rain, const RainAround *around, int32_t wanted);
static bool comes_down(const Rain *rain, int32_t drop, int32_t cell);
static void land(Rain *rain, int32_t drop, int32_t cell);
static void drip(Rain *rain, const WindField *wind);
static Vec3 on_eaves(Rain *rain, const RainCover *roof, Vec2 x_m);
static Vec3 under_leaves(Rain *rain, const RainCover *leaves);
static bool leaves_drip(const Rain *rain);
static bool eaves_in_box(const Rain *rain, const RainCover *roof, Vec2 *out_x);
static void remove_drop(Rain *rain, int32_t drop);
static void put_new_drop(Rain *rain, const WindField *wind, int32_t drop);
static void fill_air(Rain *rain, const WindField *wind, int32_t wanted);
static float draw_diameter(Rain *rain);
static float draw_passing_diameter(Rain *rain);
static Vec2 draw_place(Rain *rain);
static float thickness_at(const Rain *rain, Vec2 at_m);

void rain_init(Rain *rain, uint32_t seed) {
    memset(rain, 0, sizeof *rain);
    rng_seed(&rain->rng, seed);
    rain->curtain_seed = hash_u32(seed);
}

bool rain_add_cover(Rain *rain, const RainCover *cover) {
    if (rain->cover_count == RAIN_COVERS_MAX) {
        return false;
    }
    rain->covers[rain->cover_count] = *cover;
    rain->covers[rain->cover_count++].thick_m = fmaxf(cover->thick_m, COVER_THINNEST_M);
    rain->has_map = false;
    return true;
}

void rain_settle(Rain *rain) {
    rain->is_new = true;
}

void rain_step(Rain *rain, const RainAround *around, float dt_s) {
    rain->step = around->step;
    rain->rate_mm_h = falling_mm_h(around->air);
    rain->step = around->step;
    const int32_t wanted = drops_wanted(rain->rate_mm_h);
    if (wanted == 0 && rain->count == 0 && !leaves_drip(rain)) {
        rain->is_new = false;
        return;
    }
    rain->drift_m = (Vec2){ (float)around->wind->drift_x_m, (float)around->wind->drift_y_m };
    move_box(rain, around);
    if (rain->is_new) {
        fill_air(rain, around->wind, wanted);
    }
    blow(rain, around->wind, dt_s);
    fall(rain, dt_s);
    wrap_and_land(rain, around, wanted);
    drip(rain, around->wind);
    const int32_t most = rain->count + (int32_t)ceilf((float)wanted * dt_s / FILL_S);
    while (rain->count < wanted && rain->count < most) {
        put_new_drop(rain, around->wind, rain->count++);
    }
}

/* snow is not drops */
static float falling_mm_h(const Atmosphere *air) {
    const float melted = (air->temp_c - ATMOSPHERE_SNOW_BELOW_C) /
                         (ATMOSPHERE_SLEET_BELOW_C - ATMOSPHERE_SNOW_BELOW_C);
    return air->rain_rate_mm_h * clampf(melted, 0, 1);
}

static int32_t drops_wanted(float rate_mm_h) {
    const float box_m3 = RAIN_BOX_M * RAIN_BOX_M * RAIN_HIGH_M;
    const float drops = rain_drops_per_m3(rate_mm_h) * box_m3 / RAIN_THINNED;
    return drops < FALLING_MAX ? (int32_t)drops : FALLING_MAX;
}

float rain_fall_mps(float diameter_mm) {
    return FALL_MOST_MPS - FALL_LESS_MPS * expf(-FALL_PER_MM * diameter_mm);
}

float rain_slope_per_mm(float rate_mm_h) {
    return SLOPE_AT_1_MM_H * powf(rate_mm_h, SLOPE_POWER);
}

/* Marshall and Palmer's own N0 of 8000 gives up to a fifth more water than R: here N0 is what
 * makes the drops bring exactly R down. */
float rain_drops_per_m3(float rate_mm_h) {
    if (rate_mm_h <= 0) {
        return 0;
    }
    const float slope = rain_slope_per_mm(rate_mm_h), steeper = slope + FALL_PER_MM;
    const float mm3_m2_s = PI_F / 6 * 6 * /* the integral of D^3 exp(-L D) is 6 / L^4 */
                           (FALL_MOST_MPS / (slope * slope * slope * slope) -
                            FALL_LESS_MPS / (steeper * steeper * steeper * steeper));
    const float n0 = rate_mm_h / (MM_H_PER_MM3_M2_S * mm3_m2_s);
    return n0 / slope * (expf(-slope * RAIN_LEAST_MM) - expf(-slope * RAIN_MOST_MM));
}

bool rain_has_crown(float diameter_mm, float fall_mps) {
    const float d_m = diameter_mm * M_PER_MM;
    const float weber = WATER_DENSITY_KGM3 * fall_mps * fall_mps * d_m / WATER_SURFACE_TENSION_NPM;
    const float ohnesorge =
        WATER_VISCOSITY_PAS / sqrtf(WATER_DENSITY_KGM3 * WATER_SURFACE_TENSION_NPM * d_m);
    return weber * powf(ohnesorge, -0.4f) > CROWN_LEAST;
}

/* The box goes with her in whole cells; only what comes into it is looked at anew. */
static void move_box(Rain *rain, const RainAround *around) {
    const int32_t ix = floor_to_i32(around->centre_m.x / RAIN_CELL_M) - RAIN_CELLS / 2;
    const int32_t iy = floor_to_i32(around->centre_m.y / RAIN_CELL_M) - RAIN_CELLS / 2;
    const int32_t east = ix - rain->first_ix, north = iy - rain->first_iy;
    const bool is_far = abs(east) >= RAIN_CELLS || abs(north) >= RAIN_CELLS;
    rain->is_new |= is_far && rain->has_map && rain->count > 0; /* she was put elsewhere */
    const CellRange all = { ix, iy, ix + RAIN_CELLS, iy + RAIN_CELLS };
    rain->base_m = terrain_height(around->terrain, around->centre_m.x, around->centre_m.y);
    rain->first_ix = ix;
    rain->first_iy = iy;
    if (is_far || !rain->has_map || rain->collider_changes != around->colliders->changes) {
        rain->has_map = true;
        rain->collider_changes = around->colliders->changes;
        map_cells(rain, around, all);
        return;
    }
    if (east != 0) {
        const int32_t ix0 = east > 0 ? all.ix1 - east : ix;
        map_cells(rain, around, (CellRange){ ix0, iy, ix0 + abs(east), all.iy1 });
    }
    if (north != 0) {
        const int32_t iy0 = north > 0 ? all.iy1 - north : iy;
        map_cells(rain, around, (CellRange){ ix, iy0, all.ix1, iy0 + abs(north) });
    }
}

static void map_cells(Rain *rain, const RainAround *around, CellRange cells) {
    const float sea_m = around->terrain->sea_level_m;
    for (int32_t iy = cells.iy0; iy < cells.iy1; iy++) {
        for (int32_t ix = cells.ix0; ix < cells.ix1; ix++) {
            const Vec2 at = cell_middle(ix, iy);
            const float ground_m = terrain_height(around->terrain, at.x, at.y);
            const int32_t cell = cell_index(ix, iy);
            rain->floor_m[cell] = fmaxf(ground_m, sea_m);
            rain->floor_surface[cell] = sea_m > ground_m ? RAIN_ON_WATER : RAIN_ON_GROUND;
            rain->cover_m[cell] = rain->cover_under_m[cell] = NOTHING_M;
        }
    }
    ColliderId near[COLLIDERS_NEAR_MAX];
    const Vec2 low = cell_middle(cells.ix0, cells.iy0), high = cell_middle(cells.ix1, cells.iy1);
    const int32_t count =
        colliders_query_circle(around->colliders, vec2_lerp(low, high, 0.5f),
                               0.5f * vec2_len(vec2_sub(high, low)), near, COLLIDERS_NEAR_MAX);
    for (int32_t i = 0; i < count; i++) {
        map_collider(rain, &colliders_get(around->colliders, near[i])->shape, cells);
    }
    for (int32_t i = 0; i < rain->cover_count; i++) {
        map_cover(rain, &rain->covers[i], cells);
    }
    for (int32_t iy = cells.iy0; iy < cells.iy1; iy++) {
        for (int32_t ix = cells.ix0; ix < cells.ix1; ix++) {
            const int32_t cell = cell_index(ix, iy);
            rain->highest_m[cell] = fmaxf(rain->floor_m[cell], rain->cover_m[cell]);
        }
    }
}

static void map_collider(Rain *rain, const Shape *shape, CellRange cells) {
    const float r = shape->radius_m;
    const CellRange under =
        cells_under(shape->at, (Vec2){ shape->half_m.x + r, shape->half_m.y + r }, cells);
    for (int32_t iy = under.iy0; iy < under.iy1; iy++) {
        for (int32_t ix = under.ix0; ix < under.ix1; ix++) {
            const Vec2 at = cell_middle(ix, iy);
            const float inside_m = -shape_footprint_gap(shape, at).gap_m;
            const int32_t cell = cell_index(ix, iy);
            if (inside_m < 0) {
                continue;
            }
            const float away_m = r - inside_m;
            const float top_m =
                shape->z1 + (shape->round_ends ? sqrtf(fmaxf(r * r - away_m * away_m, 0)) : 0);
            if (top_m > rain->floor_m[cell]) {
                rain->floor_m[cell] = top_m;
                rain->floor_surface[cell] = RAIN_ON_SOLID;
            }
        }
    }
}

static void map_cover(Rain *rain, const RainCover *cover, CellRange cells) {
    const CellRange under = cells_under(cover->at, cover->half_m, cells);
    for (int32_t iy = under.iy0; iy < under.iy1; iy++) {
        for (int32_t ix = under.ix0; ix < under.ix1; ix++) {
            const Vec2 off = vec2_sub(cell_middle(ix, iy), cover->at);
            const Vec2 part = { off.x / cover->half_m.x, off.y / cover->half_m.y };
            const float top_m = cover->top_m + vec2_dot(off, cover->rise);
            const int32_t cell = cell_index(ix, iy);
            if (top_m > rain->cover_m[cell] && !(cover->is_round && vec2_len(part) > 1)) {
                rain->cover_m[cell] = top_m;
                rain->cover_under_m[cell] = top_m - cover->thick_m;
                rain->cover_id[cell] = (uint8_t)(cover - rain->covers);
            }
        }
    }
}

/* those with their middle in the rectangle */
static CellRange cells_under(Vec2 at, Vec2 half_m, CellRange within) {
    const int32_t ix0 = floor_to_i32((at.x - half_m.x) / RAIN_CELL_M + 0.5f);
    const int32_t iy0 = floor_to_i32((at.y - half_m.y) / RAIN_CELL_M + 0.5f);
    const int32_t ix1 = floor_to_i32((at.x + half_m.x) / RAIN_CELL_M + 0.5f);
    const int32_t iy1 = floor_to_i32((at.y + half_m.y) / RAIN_CELL_M + 0.5f);
    return (CellRange){ ix0 > within.ix0 ? ix0 : within.ix0, iy0 > within.iy0 ? iy0 : within.iy0,
                        ix1 < within.ix1 ? ix1 : within.ix1, iy1 < within.iy1 ? iy1 : within.iy1 };
}

static Vec2 cell_middle(int32_t ix, int32_t iy) {
    return (Vec2){ ((float)ix + 0.5f) * RAIN_CELL_M, ((float)iy + 0.5f) * RAIN_CELL_M };
}

static int32_t cell_index(int32_t ix, int32_t iy) {
    return (ix & (RAIN_CELLS - 1)) + (iy & (RAIN_CELLS - 1)) * RAIN_CELLS;
}

static int32_t cell_at(float x_m, float y_m) {
    return cell_index(floor_to_i32(x_m * (1 / RAIN_CELL_M)), floor_to_i32(y_m * (1 / RAIN_CELL_M)));
}

/* A drop takes on the wind with a lag of v / g: 0.2 s when it is small, 0.9 s when it is large. */
static void blow(Rain *rain, const WindField *wind, float dt_s) {
    float factor[WIND_LEVELS];
    wind_levels(factor);
    for (int32_t i = (int32_t)(rain->step % BLOWN_EVERY); i < rain->count; i += BLOWN_EVERY) {
        const float share = factor[level_of(rain, rain->z_m[i])];
        const Vec2 mps = vec2_scale(wind_at_ref(wind, rain->x_m[i], rain->y_m[i]), share);
        const Vec2 air = blown_along(mps, rain->fall_mps[i]);
        const float taken = fminf(BLOWN_EVERY * dt_s * GRAVITY_MPS2 / rain->fall_mps[i], 1);
        rain->east_mps[i] += (air.x - rain->east_mps[i]) * taken;
        rain->north_mps[i] += (air.y - rain->north_mps[i]) * taken;
        if (rain->diameter_mm[i] == DRIP_MM) { /* it falls from rest */
            const float faster_mps = rain->fall_mps[i] + BLOWN_EVERY * dt_s * GRAVITY_MPS2;
            rain->fall_mps[i] = fminf(faster_mps, rain_fall_mps(DRIP_MM));
        }
    }
    const Vec2 middle =
        cell_middle(rain->first_ix + RAIN_CELLS / 2, rain->first_iy + RAIN_CELLS / 2);
    if (rain->rate_mm_h > 0) {
        const float d_mm = MEDIAN_VOLUME / rain_slope_per_mm(rain->rate_mm_h);
        const Vec2 mps = vec2_scale(wind_at_ref(wind, middle.x, middle.y), factor[WIND_LEVELS / 4]);
        const float fall_mps = rain_fall_mps(d_mm);
        rain->slant = vec2_scale(blown_along(mps, fall_mps), 1 / fall_mps);
    }
}

/* so fast a drop goes aside in the end, see LEAN_MOST */
static Vec2 blown_along(Vec2 wind_mps, float fall_mps) {
    const float halfway_mps = LEAN_HALFWAY * fall_mps;
    const float speeds = vec2_dot(wind_mps, wind_mps) + halfway_mps * halfway_mps;
    return vec2_scale(wind_mps, LEAN_MOST * fall_mps / sqrtf(speeds));
}

static void wind_levels(float out_factor[WIND_LEVELS]) {
    for (int32_t i = 0; i < WIND_LEVELS; i++) {
        out_factor[i] =
            wind_height_factor(((float)i + 0.5f) * WIND_LEVEL_M, WIND_ROUGHNESS_SHORT_GRASS_M);
    }
}

static int32_t level_of(const Rain *rain, float z_m) {
    return (int32_t)clampf((z_m - rain->base_m) * (1 / WIND_LEVEL_M), 0, WIND_LEVELS - 1);
}

static void fall(Rain *rain, float dt_s) {
    const int32_t count = rain->count;
    for (int32_t i = 0; i < count; i++) {
        rain->x_m[i] += rain->east_mps[i] * dt_s;
        rain->y_m[i] += rain->north_mps[i] * dt_s;
        rain->z_m[i] -= rain->fall_mps[i] * dt_s;
    }
}

/* What leaves the box on one side comes in on the other: there is as much rain out there. */
static void wrap_and_land(Rain *rain, const RainAround *around, int32_t wanted) {
    const float west = (float)rain->first_ix * RAIN_CELL_M;
    const float south = (float)rain->first_iy * RAIN_CELL_M;
    for (int32_t i = rain->count - 1; i >= 0; i--) { /* backwards: the last one fills a gap */
        const float x = rain->x_m[i] - west, y = rain->y_m[i] - south;
        const bool is_out = !(x >= 0 && x < RAIN_BOX_M && y >= 0 && y < RAIN_BOX_M);
        if (is_out && rain->diameter_mm[i] == DRIP_MM) { /* no roof on the other side */
            remove_drop(rain, i);
            continue;
        }
        if (is_out) {
            rain->x_m[i] -= RAIN_BOX_M * floorf(x / RAIN_BOX_M);
            rain->y_m[i] -= RAIN_BOX_M * floorf(y / RAIN_BOX_M);
        }
        const int32_t cell = cell_at(rain->x_m[i], rain->y_m[i]);
        if (rain->z_m[i] > rain->highest_m[cell]) {
            continue;
        }
        if (!is_out) { /* else it is only gone: it would have come from below a roof */
            if (!comes_down(rain, i, cell)) {
                continue;
            }
            land(rain, i, cell);
        }
        if (rain->count > wanted) {
            remove_drop(rain, i);
        } else {
            put_new_drop(rain, around->wind, i);
        }
    }
}

static bool comes_down(const Rain *rain, int32_t drop, int32_t cell) {
    const float z = rain->z_m[drop];
    return z <= rain->floor_m[cell] || (z <= rain->cover_m[cell] && z > rain->cover_under_m[cell]);
}

static void land(Rain *rain, int32_t drop, int32_t cell) {
    RainCover *cover = &rain->covers[rain->cover_id[cell]];
    const float z = rain->z_m[drop];
    const bool on_floor = z <= rain->floor_m[cell];
    const float top_m = on_floor ? rain->floor_m[cell] : rain->cover_m[cell];
    const float d_mm = rain->diameter_mm[drop];
    rain->landings[rain->landed++ % RAIN_LANDINGS] = (RainLanding){
        .at = { rain->x_m[drop], rain->y_m[drop], z > top_m - SIDE_M ? top_m : z },
        .diameter_mm = d_mm,
        .step = rain->step,
        .surface = on_floor ? rain->floor_surface[cell] : (uint8_t)cover->surface,
        .has_crown = rain_has_crown(d_mm, rain->fall_mps[drop]),
    };
    if (!on_floor && cover->surface != RAIN_ON_SOLID) {
        cover->held_mm3 += d_mm * d_mm * d_mm;
    }
}

/* A roof lets all go at once, leaves a little at a time: they drip on when the rain is over. */
static void drip(Rain *rain, const WindField *wind) {
    for (int32_t i = 0; i < rain->cover_count; i++) {
        RainCover *cover = &rain->covers[i];
        const bool is_roof = cover->surface == RAIN_ON_ROOF;
        Vec2 x_m = { 0 };
        if (is_roof && !eaves_in_box(rain, cover, &x_m)) {
            cover->held_mm3 = 0; /* it falls where nobody is */
        }
        while (cover->held_mm3 >= DRIP_MM3 && rain->count < RAIN_DROPS_MAX) {
            if (!is_roof &&
                rng_unit(&rain->rng) * LEAVES_DRIP_S * SIM_HZ * DRIP_MM3 > cover->held_mm3) {
                break;
            }
            const int32_t drop = rain->count++;
            const Vec3 from = is_roof ? on_eaves(rain, cover, x_m) : under_leaves(rain, cover);
            cover->held_mm3 -= DRIP_MM3;
            put_new_drop(rain, wind, drop);
            rain->x_m[drop] = from.x;
            rain->y_m[drop] = from.y;
            rain->z_m[drop] = from.z;
            rain->diameter_mm[drop] = DRIP_MM;
            rain->east_mps[drop] = rain->north_mps[drop] = 0;
            rain->fall_mps[drop] = DRIP_BEGINS_MPS;
        }
    }
}

/* Somewhere along the lower edge, from x to x. ponytail: the edges run east-west, as the walls do.
 */
static Vec3 on_eaves(Rain *rain, const RainCover *roof, Vec2 x_m) {
    const float down_m = roof->rise.y > 0 ? -roof->half_m.y : roof->half_m.y;
    return (Vec3){ lerpf(x_m.x, x_m.y, rng_unit(&rain->rng)),
                   roof->at.y + down_m * (1 + RAIN_CELL_M / roof->half_m.y),
                   roof->top_m + down_m * roof->rise.y - roof->thick_m };
}

static Vec3 under_leaves(Rain *rain, const RainCover *leaves) {
    const float turn = 2 * PI_F * rng_unit(&rain->rng), out = sqrtf(rng_unit(&rain->rng));
    return (Vec3){ leaves->at.x + out * cosf(turn) * leaves->half_m.x,
                   leaves->at.y + out * sinf(turn) * leaves->half_m.y,
                   leaves->top_m - leaves->thick_m };
}

static bool leaves_drip(const Rain *rain) {
    for (int32_t i = 0; i < rain->cover_count; i++) {
        if (rain->covers[i].held_mm3 >= DRIP_MM3) {
            return true;
        }
    }
    return false;
}

/* from where to where, along x */
static bool eaves_in_box(const Rain *rain, const RainCover *roof, Vec2 *out_x) {
    const float west = (float)rain->first_ix * RAIN_CELL_M;
    const float south = (float)rain->first_iy * RAIN_CELL_M;
    const float edge_m = roof->half_m.y + RAIN_CELL_M;
    const float y = roof->at.y + (roof->rise.y > 0 ? -edge_m : edge_m);
    out_x->x = fmaxf(roof->at.x - roof->half_m.x, west);
    out_x->y = fminf(roof->at.x + roof->half_m.x, west + RAIN_BOX_M);
    return out_x->x < out_x->y && y >= south && y < south + RAIN_BOX_M;
}

static void remove_drop(Rain *rain, int32_t drop) {
    const int32_t last = --rain->count;
    rain->x_m[drop] = rain->x_m[last];
    rain->y_m[drop] = rain->y_m[last];
    rain->z_m[drop] = rain->z_m[last];
    rain->east_mps[drop] = rain->east_mps[last];
    rain->north_mps[drop] = rain->north_mps[last];
    rain->fall_mps[drop] = rain->fall_mps[last];
    rain->diameter_mm[drop] = rain->diameter_mm[last];
}

/* through the lid of the box, where fast drops come more often than slow ones */
static void put_new_drop(Rain *rain, const WindField *wind, int32_t drop) {
    const Vec2 at = draw_place(rain);
    rain->diameter_mm[drop] = draw_passing_diameter(rain);
    rain->fall_mps[drop] = rain_fall_mps(rain->diameter_mm[drop]);
    rain->x_m[drop] = at.x;
    rain->y_m[drop] = at.y;
    rain->z_m[drop] =
        rain->base_m + RAIN_HIGH_M - rain->fall_mps[drop] / SIM_HZ * rng_unit(&rain->rng);
    const Vec2 blown = blown_along(wind_at_ref(wind, at.x, at.y), rain->fall_mps[drop]);
    rain->east_mps[drop] = blown.x;
    rain->north_mps[drop] = blown.y;
}

/* as it is when it has rained for a while: at any height, but not under a roof */
static void fill_air(Rain *rain, const WindField *wind, int32_t wanted) {
    float factor[WIND_LEVELS];
    wind_levels(factor);
    rain->is_new = false;
    rain->count = 0;
    for (int32_t i = 0; i < wanted; i++) {
        const int32_t drop = rain->count++;
        put_new_drop(rain, wind, drop);
        rain->diameter_mm[drop] = draw_diameter(rain);
        rain->fall_mps[drop] = rain_fall_mps(rain->diameter_mm[drop]);
        rain->z_m[drop] = rain->base_m + RAIN_HIGH_M * rng_unit(&rain->rng);
        const float share = factor[level_of(rain, rain->z_m[drop])];
        rain->east_mps[drop] *= share;
        rain->north_mps[drop] *= share;
        if (rain->z_m[drop] <= rain->highest_m[cell_at(rain->x_m[drop], rain->y_m[drop])]) {
            remove_drop(rain, drop);
        }
    }
}

/* from exp(-L D) between the limits: of those in the air */
static float draw_diameter(Rain *rain) {
    const float slope = rain_slope_per_mm(fmaxf(rain->rate_mm_h, 0.1f));
    const float cut = 1 - expf(-slope * (RAIN_MOST_MM - RAIN_LEAST_MM));
    return RAIN_LEAST_MM - logf(1 - cut * rng_unit(&rain->rng)) / slope;
}

/* of those that pass a level: as many as their speed brings */
static float draw_passing_diameter(Rain *rain) {
    float d_mm;
    do {
        d_mm = draw_diameter(rain);
    } while (rng_unit(&rain->rng) * FALL_MOST_MPS > rain_fall_mps(d_mm));
    return d_mm;
}

static Vec2 draw_place(Rain *rain) {
    Vec2 at = { 0, 0 };
    for (int32_t i = 0; i < CURTAIN_TRIES; i++) {
        at.x = (float)rain->first_ix * RAIN_CELL_M + RAIN_BOX_M * rng_unit(&rain->rng);
        at.y = (float)rain->first_iy * RAIN_CELL_M + RAIN_BOX_M * rng_unit(&rain->rng);
        if (rng_unit(&rain->rng) * CURTAIN_THICKEST < thickness_at(rain, at)) {
            break;
        }
    }
    return at;
}

/* of the rain at the top, 1 on average */
static float thickness_at(const Rain *rain, Vec2 at_m) {
    const float n = noise2((at_m.x - rain->drift_m.x) / CURTAIN_M,
                           (at_m.y - rain->drift_m.y) / CURTAIN_M, rain->curtain_seed);
    return clampf(1 + CURTAIN_PER_NOISE * (n - 0.5f), CURTAIN_THINNEST, CURTAIN_THICKEST);
}

/* up the way a middling drop comes down, until something is in it */
float rain_rate_at(const Rain *rain, Vec2 at_m) {
    if (rain->rate_mm_h <= 0 || !rain->has_map) {
        return 0;
    }
    const float west = (float)rain->first_ix * RAIN_CELL_M;
    const float south = (float)rain->first_iy * RAIN_CELL_M;
    const float up_m = RAIN_CELL_M / fmaxf(vec2_len(rain->slant), 1);
    float z = NOTHING_M;
    for (float up = 0; up < RAIN_HIGH_M; up += up_m) {
        const Vec2 at = vec2_sub(at_m, vec2_scale(rain->slant, up));
        if (!(at.x >= west && at.x < west + RAIN_BOX_M && at.y >= south &&
              at.y < south + RAIN_BOX_M)) {
            if (up == 0) {
                return 0;
            }
            break;
        }
        const int32_t cell = cell_at(at.x, at.y);
        z = up == 0 ? rain->floor_m[cell] : z + up_m;
        const bool is_in_cover = z <= rain->cover_m[cell] && z > rain->cover_under_m[cell];
        if (is_in_cover || z < rain->floor_m[cell]) {
            return 0;
        }
    }
    const Vec2 from = vec2_sub(at_m, vec2_scale(rain->slant, RAIN_HIGH_M));
    return rain->rate_mm_h * thickness_at(rain, from);
}

float rain_over_floor_m(const Rain *rain, int32_t drop) {
    return rain->z_m[drop] - rain->highest_m[cell_at(rain->x_m[drop], rain->y_m[drop])];
}

/* the map follows from the land, the colliders and the covers */
void rain_splash(Rain *rain, Vec3 at) {
    rain->landings[rain->landed++ % RAIN_LANDINGS] =
        (RainLanding){ at, RAIN_MOST_MM, rain->step, RAIN_BY_FOOT, 1 };
    rain->landings[rain->landed++ % RAIN_LANDINGS] =
        (RainLanding){ at, RAIN_MOST_MM, rain->step, RAIN_ON_WATER, 0 };
}

uint32_t rain_hash(const Rain *rain) {
    const size_t drops = (size_t)rain->count * sizeof(float);
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &rain->rng.state, sizeof rain->rng.state);
    hash = fnv1a_bytes(hash, &rain->rate_mm_h, sizeof rain->rate_mm_h);
    hash = fnv1a_bytes(hash, &rain->count, sizeof rain->count);
    hash = fnv1a_bytes(hash, &rain->landed, sizeof rain->landed);
    hash = fnv1a_bytes(hash, &rain->cover_count, sizeof rain->cover_count);
    hash = fnv1a_bytes(hash, &rain->is_new, sizeof rain->is_new);
    hash = fnv1a_bytes(hash, &rain->slant, sizeof rain->slant);
    const float *const fields[] = { rain->x_m,        rain->y_m,       rain->z_m,
                                    rain->east_mps,   rain->north_mps, rain->fall_mps,
                                    rain->diameter_mm };
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
        hash = fnv1a_bytes(hash, fields[i], drops);
    }
    for (int32_t i = 0; i < rain->cover_count; i++) {
        hash = fnv1a_bytes(hash, &rain->covers[i].held_mm3, sizeof rain->covers[i].held_mm3);
    }
    return hash;
}
