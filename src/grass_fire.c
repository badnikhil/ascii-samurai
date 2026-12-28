#include "grass_fire.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fnv.h"
#include "hash.h"

#define TICK_STEPS 4 /* PERF: it is worked out 15 times a second */
#define TICK_S (TICK_STEPS * SIM_DT_S)
#define MOST_BURNING 1200 /* PERF: cells, 300 m2: beyond that nothing more catches */

/* The front. Grass fires go at about a tenth of the speed of the wind at 10 m (a rule of thumb for
 * dry fuel: Cruz and Alexander 2019). In still air, and against the wind, they creep: true is 0.03
 * to 0.1 m/s; TASTE: a little faster, or one would not see it. */
#define STILL_MPS 0.12f
#define PER_WIND 0.10f
#define DOUBLES_EVERY_DEG 10.0f /* uphill (McArthur) */
#define DOWNHILL_MOST_DEG 10.0f
#define UPHILL_MOST_DEG 30.0f

/* the grass */
#define LEAST_FUEL_M 0.04f
#define FULL_FUEL_M 0.25f  /* thinner or shorter grass takes longer to catch, */
#define THIN_CATCHES 0.4f  /* down to so much of its speed */
#define WET_STOPS 0.5f     /* wetness of the ground from which on its grass does not catch */
#define UNEVEN 0.35f       /* one cell catches so much sooner or later than the next */
#define COOLS_S 4.0f       /* what is no longer warmed */
#define BURNS_LEAST_S 2.5f /* the shortest turf; */
#define BURNS_S_PER_M 6.0f /* tall grass longer */
#define GROWS_S 1.4f /* small tongues first, slowly, then its flames shoot up */
/* Its blades go up in tall flames; stalks and litter then burn on low, and still light what is
 * beside them. In shares of that time: */
#define TALL_UNTIL 0.25f
#define LOW_FROM 0.50f
#define LOW 0.18f
#define DIES_FROM 0.80f
#define BLACK_AT 0.10f    /* the blades char at once, */
#define GONE_AT 0.25f     /* and soon only stubble is left of them, */
#define STUBBLE_CM 4.0f   /* too short to catch fire again: LEAST_FUEL_M */
#define FRONT_CELLS 18.0f /* with so many it burns as a front does; fewer have lower flames, */
#define ALONE 0.35f       /* down to so much of its height */
#define WARMS_FROM 0.02f /* flames of this height warm as well as any: the front keeps its pace */
#define GLOWS_S 11.0f

/* sparks that fly ahead of it and set the grass on fire where they come down */
#define SPARKS_PER_S 0.0015f /* of each cell in full flames: more, and they outrun the front */
#define SPARK_LEAST_S 0.15f
#define SPARK_MOST_S 0.5f /* so long the wind carries one that still glows, */
#define SPARK_MOST_M 1.8f /* and no farther: a path is 3 m wide and stops the fire */
#define SPARK_WIND_MPS 2.0f

/* Byram 1959: flames of 0.0775 I^0.46 m, where a metre of the front gives I kW */
#define BYRAM_M 0.0775f
#define BYRAM_POWER 0.46f
#define GRASS_KJ_PER_KG 18000
#define GRASS_KG_PER_M3 0.5f /* half a kilogram on each square metre of tall grass */
#define OIL_S 1.3f
#define OIL_RISES_S 0.6f
#define OIL_FLAME_M 1.0f
/* The heat of flames goes with how much of the view they fill; the last as measured on her: */
#define FELT_WITHIN_M 6.0f
#define FLAME_TOO_NEAR_M2 0.3f
#define TOO_MUCH 4.2f

/* a downpour of 20 mm/h has it out in some 5 s; TASTE, as in fire.c */
#define SOAKS_PER_MM 0.030f
#define DRIES_PER_S 0.055f
#define HISSES_AT_MM_H 8.0f
#define OUT_BELOW 0.05f

/* an open fire on the ground reaches so far over its edge, and farther downwind */
#define LICKS_M 0.35f
#define LICKS_PER_WIND 0.12f
#define OPEN_FIRE_BURNS 0.3f

typedef struct {
    int32_t dx, dy;
} Way;
/* all round, and between those: with eight ways only a front ran in eight corners */
static const Way WAYS[] = { { 1, 0 },   { 0, 1 },  { -1, 0 },  { 0, -1 }, { 1, 1 },  { -1, 1 },
                            { -1, -1 }, { 1, -1 }, { 2, 1 },   { 1, 2 },  { -1, 2 }, { -2, 1 },
                            { -2, -1 }, { -1, -2 }, { 1, -2 }, { 2, -1 } };
enum {
    WAY_COUNT = sizeof WAYS / sizeof WAYS[0],
    TUFTS = GRASS_FIRE_GROUND_CELLS * GRASS_FIRE_GROUND_CELLS /* in each cell */
};

static void follow_ground(GrassFire *fire, const GroundGrid *grid);
static bool lick_beside_fires(GrassFire *fire, const GrassFireAround *around);
static void warm_round(GrassFire *fire, const GrassFireAround *around, GroundCell cell);
static void warm(GrassFire *fire, GroundCell cell, float per_s);
static void soak(GrassFire *fire, float rain_mm_h);
static void wait_to_catch(GrassFire *fire, const GrassFireAround *around, GroundCell cell);
static void catch_fire(GrassFire *fire, GroundCell cell, float fuel_m, float oil);
static void mark_scar(GrassFire *fire, GroundCell at);
static void burn(GrassFire *fire, const GrassFireAround *around, GroundCell cell);
static void blacken(GrassFire *fire, Grass *grass, GroundCell cell, float share);
static void throw_spark(GrassFire *fire, const GrassFireAround *around, GroundCell from);
static float oil_burns(const GrassFireCell *cell);
static int32_t tuft_of(const Grass *grass, GroundCell cell, int32_t nth);
static float fuel_m_at(const Grass *grass, GroundCell cell);
static float readiness(const GrassFireAround *around, GroundCell cell, float fuel_m);

bool grass_fire_init(GrassFire *fire, const GroundGrid *grid) {
    fire->burnt_cols = grid->cols / GRASS_FIRE_GROUND_CELLS;
    fire->burnt_rows = grid->rows / GRASS_FIRE_GROUND_CELLS;
    fire->burnt = calloc((size_t)fire->burnt_cols * (size_t)fire->burnt_rows, 1);
    if (!fire->burnt) {
        fprintf(stderr, "grass fire: out of memory\n");
    }
    return fire->burnt;
}

void grass_fire_shutdown(GrassFire *fire) {
    free(fire->burnt);
    fire->burnt = NULL;
}

bool grass_fire_light(GrassFire *fire, const GrassFireAround *around, Vec2 at_m,
                      bool with_oil) {
    follow_ground(fire, around->grass->grid);
    const GroundCell cell = grass_fire_cell_of(at_m);
    if (!ground_rect_contains(fire->rect, cell)) {
        return false;
    }
    const float fuel_m = fuel_m_at(around->grass, cell);
    if (readiness(around, cell, fuel_m) <= 0 ||
        fire->cells[grass_fire_index(cell)].burns_s > 0) {
        return false;
    }
    catch_fire(fire, cell, fuel_m, with_oil ? 1 : 0);
    return true;
}

void grass_fire_step(GrassFire *fire, const GrassFireAround *around) {
    if (++fire->steps % TICK_STEPS != 0) {
        return;
    }
    follow_ground(fire, around->grass->grid);
    if (!lick_beside_fires(fire, around) && !fire->is_alive && !around->things_burn) {
        return;
    }
    soak(fire, around->rain_mm_h);
    const GroundRect rect = fire->rect;
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const GroundCell cell = { ix, iy };
            if (fire->cells[grass_fire_index(cell)].burns_s > 0) {
                warm_round(fire, around, cell);
            }
        }
    }
    int32_t burning = 0;
    float flames = 0;
    bool is_alive = around->things_burn;
    Vec2 sum_m = { 0, 0 };
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const GroundCell at = { ix, iy };
            GrassFireCell *cell = &fire->cells[grass_fire_index(at)];
            cell->glows = fmaxf(cell->glows - TICK_S / GLOWS_S * (1 + 2 * fire->soaked), 0);
            if (cell->burns_s > 0) {
                burn(fire, around, at);
            } else {
                wait_to_catch(fire, around, at);
            }
            burning += cell->burns_s > 0;
            flames += cell->flames;
            is_alive |= cell->burns_s > 0 || cell->heat > 0 || cell->glows > 0;
            sum_m = vec2_add(sum_m, vec2_scale(grass_fire_centre(at), cell->flames));
        }
    }
    fire->burning = burning;
    fire->flames = flames;
    fire->is_alive = is_alive;
    if (flames > 0) {
        fire->middle_m = vec2_scale(sum_m, 1 / flames);
    }
    memset(fire->warmed_per_s, 0, sizeof fire->warmed_per_s);
}

uint32_t grass_fire_hash(uint32_t hash, const GrassFire *fire) {
    if (fire->caught == 0) {
        return hash;
    }
    hash = fnv1a_bytes(hash, &fire->caught, sizeof fire->caught);
    return fnv1a_bytes(hash, fire->cells, sizeof fire->cells);
}

const GrassFireCell *grass_fire_at(const GrassFire *fire, GroundCell cell) {
    return ground_rect_contains(fire->rect, cell) ? &fire->cells[grass_fire_index(cell)] : NULL;
}

Vec2 grass_fire_way_off(const GrassFire *fire, Vec2 at_m, float reach_m) {
    Vec2 off = { 0, 0 };
    if (fire->burning == 0) {
        return off;
    }
    const GroundCell here = grass_fire_cell_of(at_m);
    const int32_t reach = (int32_t)(reach_m / GRASS_FIRE_CELL_M) + 1, side = 2 * reach + 1;
    float nearest_m = reach_m;
    for (int32_t i = 0; i < side * side; i++) {
        const GroundCell cell = { here.ix + i % side - reach, here.iy + i / side - reach };
        const GrassFireCell *there = grass_fire_at(fire, cell);
        const Vec2 way = vec2_sub(at_m, grass_fire_centre(cell));
        if (there && there->burns_s > 0 && vec2_len(way) < nearest_m) {
            nearest_m = vec2_len(way);
            off = way;
        }
    }
    return off;
}

bool grass_fire_bars(const GrassFire *fire, Vec2 from_m, Vec2 to_m) {
    const int32_t parts =
        fire->burning > 0 ? 1 + (int32_t)(vec2_len(vec2_sub(to_m, from_m)) / GRASS_FIRE_CELL_M) : 0;
    for (int32_t i = 1; i <= parts; i++) {
        const Vec2 on = vec2_lerp(from_m, to_m, (float)i / (float)parts);
        const GrassFireCell *there = grass_fire_at(fire, grass_fire_cell_of(on));
        if (there && there->burns_s > 0) {
            return true;
        }
    }
    return false;
}

/* The awake ground has moved along with her: cells that come in are cold. What burnt on ground that
 * falls asleep is out. */
static void follow_ground(GrassFire *fire, const GroundGrid *grid) {
    const GroundRect ground = ground_clip(grid, grid->active), was = fire->rect;
    const GroundRect rect = { ground.ix0 / GRASS_FIRE_GROUND_CELLS,
                              ground.iy0 / GRASS_FIRE_GROUND_CELLS,
                              ground.ix1 / GRASS_FIRE_GROUND_CELLS,
                              ground.iy1 / GRASS_FIRE_GROUND_CELLS };
    if (!memcmp(&rect, &was, sizeof rect)) {
        return;
    }
    fire->rect = rect;
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const GroundCell cell = { ix, iy };
            if (!ground_rect_contains(was, cell)) {
                fire->cells[grass_fire_index(cell)] = (GrassFireCell){ 0 };
            }
        }
    }
}

/* false: no fire on the ground has grass within its reach */
static bool lick_beside_fires(GrassFire *fire, const GrassFireAround *around) {
    bool any = false;
    for (int32_t i = 0; i < around->fires->count; i++) {
        const Fire *from = &around->fires->all[i];
        const Vec2 middle = { from->at.x, from->at.y };
        if (from->up_m > 0 || from->burns < OPEN_FIRE_BURNS) {
            continue;
        }
        const Vec2 wind = wind_at_ref(around->wind, middle.x, middle.y);
        const float most_m = from->wide_m + LICKS_M + LICKS_PER_WIND * vec2_len(wind);
        const GroundCell low = grass_fire_cell_of(vec2_sub(middle, (Vec2){ most_m, most_m }));
        const GroundCell high = grass_fire_cell_of(vec2_add(middle, (Vec2){ most_m, most_m }));
        for (int32_t iy = low.iy; iy <= high.iy; iy++) {
            for (int32_t ix = low.ix; ix <= high.ix; ix++) {
                const GroundCell cell = { ix, iy };
                const Vec2 off = vec2_sub(grass_fire_centre(cell), middle), way = vec2_norm(off);
                const float over_m = vec2_len(off) - from->wide_m;
                const float licks_m = LICKS_M + LICKS_PER_WIND * fmaxf(vec2_dot(wind, way), 0);
                if (over_m < licks_m && ground_rect_contains(fire->rect, cell) &&
                    fuel_m_at(around->grass, cell) > LEAST_FUEL_M) {
                    warm(fire, cell, grass_fire_front_mps(wind, way, 0) / GRASS_FIRE_CELL_M);
                    any = true;
                }
            }
        }
    }
    return any;
}

static void warm_round(GrassFire *fire, const GrassFireAround *around, GroundCell cell) {
    const Vec2 at = grass_fire_centre(cell);
    const float hot = fminf(fire->cells[grass_fire_index(cell)].flames / WARMS_FROM, 1);
    const float ground_m = terrain_height(around->terrain, at.x, at.y);
    const Vec2 wind = wind_at_ref(around->wind, at.x, at.y);
    for (int32_t i = 0; i < WAY_COUNT; i++) {
        const GroundCell to = { cell.ix + WAYS[i].dx, cell.iy + WAYS[i].dy };
        if (!ground_rect_contains(fire->rect, to) ||
            fire->cells[grass_fire_index(to)].burns_s > 0) {
            continue;
        }
        const Vec2 there = grass_fire_centre(to), way = vec2_sub(there, at);
        const float far_m = vec2_len(way);
        const float slope = (terrain_height(around->terrain, there.x, there.y) - ground_m) / far_m;
        const float mps = grass_fire_front_mps(wind, vec2_scale(way, 1 / far_m), slope);
        warm(fire, to, hot * mps / far_m);
    }
}

/* It is the fastest of its neighbours that lights a cell, not all of them together: so the front
 * goes at front_mps, however deep it is. */
static void warm(GrassFire *fire, GroundCell cell, float per_s) {
    float *warmed = &fire->warmed_per_s[grass_fire_index(cell)];
    *warmed = fmaxf(*warmed, per_s);
}

float grass_fire_flame_m(const GrassFireCell *cell, Vec2 wind_mps) {
    const float head_mps = STILL_MPS + PER_WIND * vec2_len(wind_mps);
    const float kw_per_m = GRASS_KJ_PER_KG * GRASS_KG_PER_M3 * cell->fuel_m * head_mps;
    return cell->grown * BYRAM_M * powf(kw_per_m, BYRAM_POWER) + OIL_FLAME_M * oil_burns(cell);
}

float grass_fire_felt(float seen_m2, float far_m) {
    return seen_m2 / (far_m * far_m + FLAME_TOO_NEAR_M2) / TOO_MUCH;
}

GrassFireHeat grass_fire_heat_at(const GrassFire *fire, Vec2 at_m, Vec2 wind_mps) {
    if (fire->burning == 0) {
        return (GrassFireHeat){ 0 };
    }
    const GroundCell here = grass_fire_cell_of(at_m);
    const int32_t reach = (int32_t)(FELT_WITHIN_M / GRASS_FIRE_CELL_M), side = 2 * reach + 1;
    float felt = 0;
    Vec2 off = { 0, 0 };
    for (int32_t i = 0; i < side * side; i++) {
        const GroundCell cell = { here.ix + i % side - reach, here.iy + i / side - reach };
        const GrassFireCell *there = grass_fire_at(fire, cell);
        if (!there || there->flames <= 0) {
            continue;
        }
        const Vec2 way = vec2_sub(at_m, grass_fire_centre(cell));
        const float seen_m2 = GRASS_FIRE_CELL_M * grass_fire_flame_m(there, wind_mps);
        const float heat = grass_fire_felt(seen_m2, vec2_len(way));
        felt += heat;
        off = vec2_add(off, vec2_scale(way, heat / fmaxf(vec2_len(way), 0.01f)));
    }
    const float far = vec2_len(off);
    return (GrassFireHeat){ felt, far > 0 ? vec2_scale(off, 1 / far) : off };
}

/* From one point in a steady wind a fire grows into an ellipse, and the point is one focus of it
 * (Alexander 1985). */
float grass_fire_front_mps(Vec2 wind_mps, Vec2 way, float slope) {
    const float blows_mps = vec2_len(wind_mps);
    const float head_mps = STILL_MPS + PER_WIND * blows_mps;
    const float longer = (head_mps - STILL_MPS) / (head_mps + STILL_MPS); /* the eccentricity */
    const float downwind = blows_mps > 0 ? vec2_dot(wind_mps, way) / blows_mps : 0;
    const float level_mps = head_mps * (1 - longer) / (1 - longer * downwind);
    const float climbs_deg =
        clampf(atanf(slope) * 180 / PI_F, -DOWNHILL_MOST_DEG, UPHILL_MOST_DEG);
    return level_mps * exp2f(climbs_deg / DOUBLES_EVERY_DEG);
}

static void soak(GrassFire *fire, float rain_mm_h) {
    const float soaks = SOAKS_PER_MM * rain_mm_h * (1 - fire->soaked);
    fire->soaked = clampf(fire->soaked + (soaks - DRIES_PER_S * fire->soaked) * TICK_S, 0, 1);
    fire->hisses = fminf(rain_mm_h / HISSES_AT_MM_H, 1);
}

static void wait_to_catch(GrassFire *fire, const GrassFireAround *around, GroundCell at) {
    const int32_t i = grass_fire_index(at);
    GrassFireCell *cell = &fire->cells[i];
    if (fire->warmed_per_s[i] <= 0) {
        cell->heat = fmaxf(cell->heat - TICK_S / COOLS_S, 0);
        return;
    }
    const float fuel_m = fuel_m_at(around->grass, at);
    const float uneven = 1 + UNEVEN * (2 * hash_unit(at.ix, at.iy, around->grass->seed) - 1);
    cell->heat += fire->warmed_per_s[i] * TICK_S * uneven * readiness(around, at, fuel_m);
    if (cell->heat >= 1 && fire->burning < MOST_BURNING) {
        catch_fire(fire, at, fuel_m, 0);
    }
}

/* 0: it cannot burn .. 1: thick and dry */
static float readiness(const GrassFireAround *around, GroundCell cell, float fuel_m) {
    if (fuel_m <= LEAST_FUEL_M || around->has_snow) {
        return 0;
    }
    const float wet = puddles_wetness_at(around->puddles, grass_fire_centre(cell));
    return clampf(fuel_m / FULL_FUEL_M, THIN_CATCHES, 1) * fmaxf(1 - wet / WET_STOPS, 0);
}

static void catch_fire(GrassFire *fire, GroundCell at, float fuel_m, float oil) {
    fire->cells[grass_fire_index(at)] =
        (GrassFireCell){ .burns_s = TICK_S, .fuel_m = fuel_m, .oil = oil };
    fire->soaked = fire->is_alive ? fire->soaked : 0; /* that was of an earlier fire */
    fire->is_alive = true;
    fire->burning++;
    mark_scar(fire, at);
    fire->caught++;
}

void grass_fire_scorch(GrassFire *fire, Vec2 at_m) {
    const GroundCell at = grass_fire_cell_of(at_m);
    if (!ground_rect_contains(fire->rect, at)) {
        return;
    }
    mark_scar(fire, at);
    fire->burnt[at.iy * fire->burnt_cols + at.ix] = UINT8_MAX;
    fire->cells[grass_fire_index(at)].glows = 1;
    fire->is_alive = true;
}

static void mark_scar(GrassFire *fire, GroundCell at) {
    GroundRect *scar = &fire->scar;
    if (scar->ix0 == scar->ix1) {
        *scar = (GroundRect){ at.ix, at.iy, at.ix + 1, at.iy + 1 };
    }
    scar->ix0 = at.ix < scar->ix0 ? at.ix : scar->ix0;
    scar->iy0 = at.iy < scar->iy0 ? at.iy : scar->iy0;
    scar->ix1 = at.ix >= scar->ix1 ? at.ix + 1 : scar->ix1;
    scar->iy1 = at.iy >= scar->iy1 ? at.iy + 1 : scar->iy1;
}

static void burn(GrassFire *fire, const GrassFireAround *around, GroundCell at) {
    GrassFireCell *cell = &fire->cells[grass_fire_index(at)];
    cell->burns_s += TICK_S;
    const float share = cell->burns_s / (BURNS_LEAST_S + BURNS_S_PER_M * cell->fuel_m);
    const float dry = 1 - fire->soaked;
    const float high = lerpf(LOW, 1, smoothf(LOW_FROM, TALL_UNTIL, share));
    const float joined = clampf(sqrtf((float)fire->burning / FRONT_CELLS), ALONE, 1);
    cell->grown = joined * high * smoothf(0, GROWS_S, cell->burns_s) *
                  smoothf(1, DIES_FROM, share) * dry * dry;
    cell->oil = fmaxf(cell->oil - TICK_S / OIL_S, 0);
    cell->flames = fmaxf(cell->grown, oil_burns(cell));
    const bool is_drowned = fire->soaked > 0 && cell->burns_s > GROWS_S &&
                            dry * dry < OUT_BELOW;
    if (share >= 1 || is_drowned) {
        cell->burns_s = cell->grown = cell->flames = cell->heat = 0;
        return;
    }
    cell->glows = fmaxf(cell->glows, cell->flames);
    blacken(fire, around->grass, at, share);
    throw_spark(fire, around, at);
}

/* 0 .. 1 */
static float oil_burns(const GrassFireCell *cell) {
    return smoothf(0, OIL_RISES_S, cell->burns_s) * sqrtf(cell->oil);
}

/* Its blades burn down from their tips while the flames are tall. */
static void blacken(GrassFire *fire, Grass *grass, GroundCell cell, float share) {
    uint8_t *burnt = &fire->burnt[cell.iy * fire->burnt_cols + cell.ix];
    *burnt = (uint8_t)fmaxf(*burnt, 255 * fminf(share / BLACK_AT, 1));
    for (int32_t i = 0; i < TUFTS; i++) {
        const int32_t tuft = tuft_of(grass, cell, i);
        const float whole_cm = grass->max_length_cm[tuft];
        const float left_cm = fmaxf(whole_cm * (1 - share / GONE_AT), STUBBLE_CM);
        if ((float)grass->length_cm[tuft] > left_cm) {
            grass->length_cm[tuft] = (uint8_t)left_cm;
        }
    }
}

static void throw_spark(GrassFire *fire, const GrassFireAround *around, GroundCell from) {
    const float luck = hash_unit(from.ix, from.iy, fire->steps);
    const Vec2 at = grass_fire_centre(from), wind = wind_at_ref(around->wind, at.x, at.y);
    const float flames = fire->cells[grass_fire_index(from)].flames;
    if (luck > SPARKS_PER_S * TICK_S * flames || vec2_len(wind) < SPARK_WIND_MPS) {
        return;
    }
    const float flies_s =
        lerpf(SPARK_LEAST_S, SPARK_MOST_S, hash_unit(from.iy, from.ix, fire->steps));
    const float far_m = fminf(vec2_len(wind) * flies_s, SPARK_MOST_M);
    const Vec2 lands = vec2_add(at, vec2_scale(vec2_norm(wind), far_m));
    (void)grass_fire_light(fire, around, lands, false);
}

/* the index of one of the TUFTS of a cell in the fields of the grass */
static int32_t tuft_of(const Grass *grass, GroundCell cell, int32_t nth) {
    return ground_index(grass->grid,
                        cell.ix * GRASS_FIRE_GROUND_CELLS + nth % GRASS_FIRE_GROUND_CELLS,
                        cell.iy * GRASS_FIRE_GROUND_CELLS + nth / GRASS_FIRE_GROUND_CELLS);
}

static float fuel_m_at(const Grass *grass, GroundCell cell) {
    float sum = 0;
    for (int32_t i = 0; i < TUFTS; i++) {
        const int32_t tuft = tuft_of(grass, cell, i);
        sum += (float)grass->length_cm[tuft] * GRASS_M_PER_CM * (float)grass->cover[tuft] /
               UINT8_MAX;
    }
    return sum / TUFTS;
}
