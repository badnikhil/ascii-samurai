#include "puddles.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fnv.h"
#include "noise.h"

#define UNITS_PER_M (1000.0f * PUDDLES_UNITS_PER_MM)
#define HOURS_PER_DAY 24.0
#define FULL_SUN_LUX 1e5f
#define SUN_DRIES 1.5f /* so many times more than the air alone; estimated */

/* The hollows of a yard or a path that looks level. By eye: puddles two or three steps wide, few,
 * each of one piece. */
#define HOLLOW_WIDE_M 2.6f
#define HOLLOW_DEEP_M 0.065f
#define DENT_WIDE_M 0.9f
#define DENT_DEEP_M 0.022f
#define TRODDEN_M 0.012f /* bare ground lies lower than the turf beside it */
#define TURF_COVER 60    /* of 255: less grass than this is bare ground */
/* Fine mud seals the bottom of the hollows in bare earth, so a puddle outlives the wet ground. */
#define SILT_BELOW_M 0.010f
/* A hollow is full at its brim. What comes on top runs away over level ground as a film so deep
 * and is gone: yards are laid so that no wide dip of the land becomes a pool. */
#define FILM_M 0.001f

#define STREAM_BLEND \
    0.4f               /* what blending would leave of a stream at its own post, as in footing.c */
#define WALL_UP_M 5.0f /* no water stands so high: a house is an island */
#define EAVES_M 0.25f  /* the drops off a roof come down on a strip as wide as a cell */
#define EAVES_SHARE_MOST 12.0f

#define HELD_SINCE_MIN 10.0 /* a weather that is held at the start has been there so long */
#define SLEEP_DAYS 3.0      /* older rain has gone from any ground */
#define FILM_LEFT 100       /* units: what a rain nobody watched leaves at most; the rest ran off */

enum {
    ROWS = GROUND_ACTIVE_TILES_Y,
    COLS = GROUND_ACTIVE_COLS,
    TILE = GROUND_TILE_CELLS,
    SHAPES_MAX = 16
};

/* mm/h into wet soil, estimated within the usual ranges: a meadow full of roots takes a downpour,
 * earth that is trodden daily 5 to 10, mud hardly any. */
static const float SOAKS_MM_H[SOIL_COUNT] = {
    [SOIL_TURF] = 25,   [SOIL_EARTH] = 15, [SOIL_TRODDEN] = 6, [SOIL_SILT] = 2,
    [SOIL_LITTER] = 40, [SOIL_SAND] = 60,  [SOIL_ROCK] = 0.1f, [SOIL_WATER] = 1e6f,
};

static const uint8_t SOIL_OF[GROUND_MATERIALS] = {
    [GROUND_EARTH] = SOIL_EARTH,    [GROUND_SAND] = SOIL_SAND,     [GROUND_WET_SAND] = SOIL_SAND,
    [GROUND_ROCK] = SOIL_ROCK,      [GROUND_PEBBLES] = SOIL_WATER, [GROUND_LITTER] = SOIL_LITTER,
    [GROUND_SHEATHS] = SOIL_LITTER, [GROUND_MUD] = SOIL_SILT,      [GROUND_TRODDEN] = SOIL_TRODDEN,
};

typedef struct {
    uint32_t rain, drying, soaked[SOIL_COUNT];
} Taken; /* units, by each cell */

typedef struct { /* the cells of one line of the active rect, from the west */
    uint16_t *water;
    int32_t bed[COLS];
    uint16_t holds[COLS];
    uint8_t soil[COLS], rain_share[COLS];
} Line;

typedef struct {
    uint16_t *water;
    const int32_t *bed;
} Cells;

typedef struct { /* what stands in a tile */
    Shape shapes[SHAPES_MAX];
    int32_t count;
} Solids;

static void begin(Puddles *p, const PuddlesAround *around);
static void sum_up(PuddlesSum *sum, const PuddlesAround *around);
static double water_dt_s(const SimClock *clock);
static Taken taken_since(PuddlesSum *last, const PuddlesSum *now);
static uint32_t whole_units(double from, double to);
static void ready_row(Puddles *p, const PuddlesAround *around, int32_t ty);
static uint32_t key_of(const PuddlesAround *around, int32_t tx, int32_t ty);
static void survey_tile(Puddles *p, const PuddlesAround *around, int32_t tx, int32_t ty);
static Solids solids_in(const Colliders *colliders, Vec2 middle_m);
static bool stands_on(const Solids *solids, Vec2 at);
static Soil soil_at(const PuddlesAround *around, Vec2 at, int32_t cell);
static float turf_round(const Grass *grass, GroundCell cell);
static float hollow_at(uint32_t seed, Vec2 at);
static uint8_t rain_share_at(const Rain *rain, Vec2 at);
static void wake_tile(Puddles *p, const PuddlesAround *around, int32_t tx, int32_t ty);
static Taken taken_asleep(const PuddlesAround *around, double from_day, double to_day);
static void line_read(Line *line, const Puddles *p, int32_t ix, int32_t iy);
static void rain_and_dry(Line *line, int32_t count, const Taken *taken);
static uint16_t after(uint32_t water, uint32_t rain, uint32_t soaked, uint32_t drying);
static void run_off(const Line *line, int32_t count);
static void level_pairs(Cells a, Cells b, int32_t count, int32_t stride);

static int32_t wrapped(int32_t v, int32_t size) {
    const int32_t rest = v % size;
    return rest < 0 ? rest + size : rest;
}

/* where a world cell of the active rect is in bed, soil and rain_share */
static int32_t near_index(int32_t ix, int32_t iy) {
    return wrapped(ix, COLS) + wrapped(iy, GROUND_ACTIVE_ROWS) * COLS;
}

static int32_t near_tile(int32_t tx, int32_t ty) {
    return wrapped(tx, GROUND_ACTIVE_TILES_X) + wrapped(ty, ROWS) * GROUND_ACTIVE_TILES_X;
}

double puddles_bed_m(const Puddles *p, GroundCell cell) {
    return (double)p->bed[near_index(cell.ix, cell.iy)] / (double)UNITS_PER_M;
}

float puddles_holds_mm(const Puddles *p, GroundCell cell) {
    return (float)(p->holds[near_index(cell.ix, cell.iy)] - PUDDLES_SKIN) / PUDDLES_UNITS_PER_MM;
}

bool puddles_init(Puddles *p, const GroundGrid *grid, uint32_t seed) {
    memset(p, 0, sizeof *p);
    p->grid = grid;
    p->seed = seed;
    p->water = ground_field_alloc(grid, sizeof *p->water);
    p->tile_day = malloc((size_t)grid->tile_cols * (size_t)grid->tile_rows * sizeof *p->tile_day);
    if (!p->water || !p->tile_day) {
        fprintf(stderr, "puddles: out of memory\n");
        puddles_shutdown(p);
        return false;
    }
    for (int32_t i = 0; i < grid->tile_cols * grid->tile_rows; i++) {
        p->tile_day[i] = grid->calendar_day;
    }
    return true;
}

void puddles_shutdown(Puddles *p) {
    ground_field_free(p->water);
    free(p->tile_day);
    memset(p, 0, sizeof *p);
}

void puddles_step(Puddles *p, const PuddlesAround *around) {
    const GroundRect active = ground_clip(p->grid, p->grid->active);
    const int32_t ty = p->grid->active.iy0 / TILE + (int32_t)(around->clock->step % ROWS);
    if (!p->has_begun) {
        begin(p, around);
    }
    sum_up(&p->sum, around);
    const Taken taken = taken_since(&p->row_sum[wrapped(ty, ROWS)], &p->sum);
    const GroundRect row = { active.ix0, ty * TILE, active.ix1, (ty + 1) * TILE };
    const GroundRect rect = ground_rect_intersect(row, active);
    if (rect.ix0 >= rect.ix1 || rect.iy0 >= rect.iy1) {
        return;
    }
    ready_row(p, around, ty);
    if (rect.iy1 < active.iy1) {
        ready_row(p, around, ty + 1);
    }
    const int32_t count = rect.ix1 - rect.ix0;
    Line lines[2];
    line_read(&lines[0], p, rect.ix0, rect.iy0);
    for (int32_t i = 0; rect.iy0 + i < rect.iy1; i++) {
        Line *here = &lines[i & 1], *north = &lines[(i + 1) & 1];
        rain_and_dry(here, count, &taken);
        run_off(here, count);
        if (rect.iy0 + i + 1 < active.iy1) {
            line_read(north, p, rect.ix0, rect.iy0 + i + 1);
            level_pairs((Cells){ here->water, here->bed }, (Cells){ north->water, north->bed },
                        count, 1);
        }
    }
}

/* A weather that is held has not rained for days already. */
static void begin(Puddles *p, const PuddlesAround *around) {
    p->has_begun = true;
    for (int32_t i = 0; around->air->is_held && i < p->grid->tile_cols * p->grid->tile_rows; i++) {
        p->tile_day[i] = clock_calendar_day(around->clock) - HELD_SINCE_MIN / (24 * 60);
    }
}

static void sum_up(PuddlesSum *sum, const PuddlesAround *around) {
    const double hours = water_dt_s(around->clock) / 3600;
    const SkyLight *sky = around->sky;
    const float sun = sky->sun_lux * fmaxf(sky->sun_dir.z, 0) / FULL_SUN_LUX;
    const float drying_mm_h = atmosphere_evaporation_mm_h(around->air) * (1 + SUN_DRIES * sun);
    sum->rain += hours * (double)(around->rain->rate_mm_h * PUDDLES_UNITS_PER_MM);
    sum->drying += hours * (double)(drying_mm_h * PUDDLES_UNITS_PER_MM);
    for (int32_t i = 0; i < SOIL_COUNT; i++) {
        sum->soaked[i] += hours * (double)(SOAKS_MM_H[i] * PUDDLES_UNITS_PER_MM);
    }
}

/* Rain falls and dries on while a take holds the calendar, as fast as in play. */
static double water_dt_s(const SimClock *clock) {
    return (double)fmaxf(clock_calendar_dt_s(clock), CLOCK_TIME_SCALE_DEFAULT * SIM_DT_S);
}

static Taken taken_since(PuddlesSum *last, const PuddlesSum *now) {
    Taken taken = { whole_units(last->rain, now->rain),
                    whole_units(last->drying, now->drying),
                    { 0 } };
    for (int32_t i = 0; i < SOIL_COUNT; i++) {
        taken.soaked[i] = whole_units(last->soaked[i], now->soaked[i]);
    }
    *last = *now;
    return taken;
}

/* the whole ones that were passed on the way: over many turns none is lost */
static uint32_t whole_units(double from, double to) {
    return (uint32_t)fmin(floor(to) - floor(from), UINT16_MAX);
}

/* PERF: only tiles that are new here or have changed are surveyed, some 10 us each. */
static void ready_row(Puddles *p, const PuddlesAround *around, int32_t ty) {
    const GroundRect active = ground_clip(p->grid, p->grid->active);
    for (int32_t tx = active.ix0 / TILE; tx < active.ix1 / TILE; tx++) {
        uint32_t *key = &p->tile_key[near_tile(tx, ty)];
        const uint32_t now = key_of(around, tx, ty);
        if (*key != now) {
            survey_tile(p, around, tx, ty);
            *key = now;
        }
        wake_tile(p, around, tx, ty);
    }
}

static uint32_t key_of(const PuddlesAround *around, int32_t tx, int32_t ty) {
    const uint32_t parts[] = { (uint32_t)tx,
                               (uint32_t)ty,
                               terrain_hash(around->terrain),
                               around->colliders->changes,
                               (uint32_t)around->rain->cover_count,
                               around->grass->fields_hash };
    return fnv1a_bytes(FNV1A_OFFSET_BASIS, parts, sizeof parts) | 1; /* 0: nothing yet */
}

static void survey_tile(Puddles *p, const PuddlesAround *around, int32_t tx, int32_t ty) {
    const Solids solids =
        solids_in(around->colliders,
                  (Vec2){ ((float)tx + 0.5f) * GROUND_TILE_M, ((float)ty + 0.5f) * GROUND_TILE_M });
    for (int32_t i = 0; i < TILE * TILE; i++) {
        const GroundCell cell = { tx * TILE + i % TILE, ty * TILE + i / TILE };
        const Vec2 at = ground_cell_centre(cell);
        const int32_t to = near_index(cell.ix, cell.iy);
        const float hollow_m = hollow_at(p->seed, at);
        const float bare = 1 - turf_round(around->grass, cell);
        const float up_m = stands_on(&solids, at)
                               ? WALL_UP_M
                               : fmaxf(hollow_m, 0) + (fminf(hollow_m, 0) - TRODDEN_M) * bare;
        const float ground_m = terrain_height(around->terrain, at.x, at.y);
        Soil soil = soil_at(around, at, ground_index(p->grid, cell.ix, cell.iy));
        if ((soil == SOIL_TRODDEN || soil == SOIL_EARTH) && hollow_m < -SILT_BELOW_M) {
            soil = SOIL_SILT;
        }
        p->bed[to] = (int32_t)lroundf((ground_m + up_m) * UNITS_PER_M);
        p->soil[to] = (uint8_t)soil;
        p->rain_share[to] = up_m == WALL_UP_M ? 0 : rain_share_at(around->rain, at);
        const float holds_m = p->rain_share[to] > 0 ? FILM_M - fminf(hollow_m, 0) * bare : 0;
        p->holds[to] = (uint16_t)(PUDDLES_SKIN + lroundf(holds_m * UNITS_PER_M));
    }
}

static Solids solids_in(const Colliders *colliders, Vec2 middle_m) {
    Solids solids = { .count = 0 };
    ColliderId near[SHAPES_MAX];
    const int32_t count =
        colliders_query_circle(colliders, middle_m, GROUND_TILE_M * 0.71f, near, SHAPES_MAX);
    for (int32_t i = 0; i < count; i++) {
        const Shape *shape = &colliders_get(colliders, near[i])->shape;
        if (!shape->round_ends) {
            solids.shapes[solids.count++] = *shape;
        }
    }
    return solids;
}

static bool stands_on(const Solids *solids, Vec2 at) {
    for (int32_t i = 0; i < solids->count; i++) {
        if (shape_footprint_gap(&solids->shapes[i], at).gap_m < 0) {
            return true;
        }
    }
    return false;
}

static Soil soil_at(const PuddlesAround *around, Vec2 at, int32_t cell) {
    const Terrain *terrain = around->terrain;
    const TerrainSample ground = terrain_sample(terrain, at.x, at.y);
    const Biome biome = biomes_at(around->biomes, at.x, at.y);
    const GroundPlace place = {
        .above_sea_m = (float)ground.height_m - terrain->sea_level_m,
        .slope = vec2_len((Vec2){ ground.slope_x, ground.slope_y }),
        .stream_root_m = STREAM_BLEND * sqrtf(terrain_catchment_m2(terrain, at.x, at.y)),
        .soil = BIOME_GROUND[biome],
    };
    if (place.above_sea_m < 0 || biome == BIOME_POND) {
        return SOIL_WATER;
    }
    const Soil soil = (Soil)SOIL_OF[ground_material_at(place)];
    if (soil != SOIL_EARTH && soil != SOIL_TRODDEN) {
        return soil;
    }
    if (around->grass->cover[cell] >= TURF_COVER) {
        return SOIL_TURF;
    }
    return around->biomes->biome ? soil : SOIL_TRODDEN; /* a yard: without a map all is meadow */
}

/* 1 on turf, 0 from a metre beside it. The ground rises to it gently, so the water ends in a curve
 * before the grass and not at its cells. */
static float turf_round(const Grass *grass, GroundCell cell) {
    int32_t turf = 0, all = 0;
    for (int32_t i = 0; i < 25; i++) {
        const int32_t ix = cell.ix + 2 * (i % 5 - 2), iy = cell.iy + 2 * (i / 5 - 2);
        if (ground_contains(grass->grid, ix, iy)) {
            turf += grass->cover[ground_index(grass->grid, ix, iy)] >= TURF_COVER;
            all++;
        }
    }
    return fminf(2 * (float)turf / (float)all, 1);
}

static float hollow_at(uint32_t seed, Vec2 at) {
    const float wide = noise2(at.x / HOLLOW_WIDE_M, at.y / HOLLOW_WIDE_M, seed) - 0.5f;
    const float dent = noise2(at.x / DENT_WIDE_M, at.y / DENT_WIDE_M, seed + 1) - 0.5f;
    return 2 * (wide * HOLLOW_DEEP_M + dent * DENT_DEEP_M);
}

/* Leaves keep nothing off for long: what lands on them drips through. */
static uint8_t rain_share_at(const Rain *rain, Vec2 at) {
    for (int32_t i = 0; i < rain->cover_count; i++) {
        const RainCover *cover = &rain->covers[i];
        const Vec2 away = vec2_sub(at, cover->at);
        const bool is_along = fabsf(away.x) < cover->half_m.x;
        if (cover->surface == RAIN_ON_LEAVES || !is_along) {
            continue;
        }
        const float below_m = cover->rise.y > 0 ? -away.y : away.y; /* towards the lower edge */
        if (fabsf(away.y) < cover->half_m.y) {
            return 0;
        }
        const float beyond_m = below_m - cover->half_m.y;
        if (cover->surface == RAIN_ON_ROOF && beyond_m >= 0 && beyond_m < EAVES_M) {
            return (uint8_t)fminf(1 + 2 * cover->half_m.y / EAVES_M, EAVES_SHARE_MOST);
        }
    }
    return 1;
}

/* A tile that slept, or a calendar that leapt. */
static void wake_tile(Puddles *p, const PuddlesAround *around, int32_t tx, int32_t ty) {
    const GroundGrid *grid = p->grid;
    double *day =
        &p->tile_day[tx - grid->origin_ix / TILE + (ty - grid->origin_iy / TILE) * grid->tile_cols];
    const double now = clock_calendar_day(around->clock), from = *day;
    const double turn_day = (double)clock_calendar_dt_s(around->clock) * ROWS / 86400;
    *day = now;
    if (now - from <= 2 * turn_day) {
        return;
    }
    const Taken taken = taken_asleep(around, fmax(from, now - SLEEP_DAYS), now);
    for (int32_t i = 0; i < TILE; i++) {
        uint16_t *water = p->water + ground_index(grid, tx * TILE, ty * TILE + i);
        const int32_t near = near_index(tx * TILE, ty * TILE + i);
        for (int32_t k = 0; k < TILE; k++) {
            const uint32_t left = after(0, taken.rain * (p->rain_share[near + k] > 0),
                                        taken.soaked[p->soil[near + k]], taken.drying);
            const uint32_t old = after(water[k], 0, taken.soaked[p->soil[near + k]], taken.drying);
            const uint32_t new_water = left < FILM_LEFT ? left : FILM_LEFT;
            water[k] = (uint16_t)(old > new_water ? old : new_water);
        }
    }
}

/* ponytail: all the rain first, then all the drying, so a dry day after a wet one is right and a
 * wet one after a dry one a little too dry. Hour by hour when somebody sees it. */
static Taken taken_asleep(const PuddlesAround *around, double from_day, double to_day) {
    const AtmosphereSum sum = atmosphere_sum(around->air, from_day, to_day);
    const double hours = (to_day - from_day) * HOURS_PER_DAY;
    Taken taken = { whole_units(0, (double)(sum.rain_mm * PUDDLES_UNITS_PER_MM)),
                    whole_units(0, (double)(sum.drying_mm * PUDDLES_UNITS_PER_MM)),
                    { 0 } };
    for (int32_t i = 0; i < SOIL_COUNT; i++) {
        taken.soaked[i] = whole_units(0, hours * (double)(SOAKS_MM_H[i] * PUDDLES_UNITS_PER_MM));
    }
    return taken;
}

static void line_read(Line *line, const Puddles *p, int32_t ix, int32_t iy) {
    const int32_t first = near_index(0, iy), skip = wrapped(ix, COLS), rest = COLS - skip;
    line->water = p->water + ground_index(p->grid, ix, iy);
    memcpy(line->bed, p->bed + first + skip, (size_t)rest * sizeof *line->bed);
    memcpy(line->bed + rest, p->bed + first, (size_t)skip * sizeof *line->bed);
    memcpy(line->holds, p->holds + first + skip, (size_t)rest * sizeof *line->holds);
    memcpy(line->holds + rest, p->holds + first, (size_t)skip * sizeof *line->holds);
    memcpy(line->soil, p->soil + first + skip, (size_t)rest);
    memcpy(line->soil + rest, p->soil + first, (size_t)skip);
    memcpy(line->rain_share, p->rain_share + first + skip, (size_t)rest);
    memcpy(line->rain_share + rest, p->rain_share + first, (size_t)skip);
}

static void rain_and_dry(Line *line, int32_t count, const Taken *taken) {
    for (int32_t i = 0; i < count; i++) {
        const uint16_t left = after(line->water[i], taken->rain * line->rain_share[i],
                                    taken->soaked[line->soil[i]], taken->drying);
        line->water[i] = left < line->holds[i] ? left : line->holds[i];
    }
}

/* Only what stands soaks away; the skin is given back to the air alone. */
static uint16_t after(uint32_t water, uint32_t rain, uint32_t soaked, uint32_t drying) {
    water += rain;
    if (water > PUDDLES_SKIN) {
        water -= soaked < water - PUDDLES_SKIN ? soaked : water - PUDDLES_SKIN;
    }
    water -= drying < water ? drying : water;
    return (uint16_t)(water < UINT16_MAX ? water : UINT16_MAX);
}

/* between neighbours in the line, first those after an even cell, then the others */
static void run_off(const Line *line, int32_t count) {
    for (int32_t odd = 0; odd < 2; odd++) {
        level_pairs((Cells){ line->water + odd, line->bed + odd },
                    (Cells){ line->water + odd + 1, line->bed + odd + 1 }, (count - odd) / 2, 2);
    }
}

/* Half the difference of the two levels goes over, but never more than stands on the higher one. */
static void level_pairs(Cells a, Cells b, int32_t count, int32_t stride) {
    for (int32_t i = 0; i < count; i++) {
        uint16_t *wa = a.water + i * stride, *wb = b.water + i * stride;
        const int32_t on_a = *wa > PUDDLES_SKIN ? *wa - PUDDLES_SKIN : 0;
        const int32_t on_b = *wb > PUDDLES_SKIN ? *wb - PUDDLES_SKIN : 0;
        int32_t goes = (a.bed[i * stride] + on_a - b.bed[i * stride] - on_b) / 2;
        goes = goes > on_a ? on_a : goes < -on_b ? -on_b : goes;
        goes = goes > UINT16_MAX - *wb ? UINT16_MAX - *wb : goes;
        goes = -goes > UINT16_MAX - *wa ? *wa - UINT16_MAX : goes;
        *wa = (uint16_t)(*wa - goes);
        *wb = (uint16_t)(*wb + goes);
    }
}

void puddles_tread(Puddles *p, const HeroGait *gait, Rain *rain) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Foot *foot = &gait->foot[side];
        const bool lands = foot->planted && !p->foot_was_down[side];
        p->foot_was_down[side] = foot->planted;
        if (lands && gait->vigour > 0 &&
            puddles_depth_mm(p, (Vec2){ foot->sole.x, foot->sole.y }) >= PUDDLES_DEEP_MM) {
            rain_splash(rain, foot->sole);
        }
    }
}

/* Of the water only what is awake: the rest stands still, and it is 16 million cells on the island.
 */
uint32_t puddles_hash(const Puddles *p) {
    const GroundRect awake = ground_clip(p->grid, p->grid->active);
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &p->sum, sizeof p->sum);
    for (int32_t iy = awake.iy0; iy < awake.iy1; iy++) {
        hash = fnv1a_bytes(hash, p->water + ground_index(p->grid, awake.ix0, iy),
                           (size_t)(awake.ix1 - awake.ix0) * sizeof *p->water);
    }
    return fnv1a_bytes(hash, p->foot_was_down, sizeof p->foot_was_down);
}
