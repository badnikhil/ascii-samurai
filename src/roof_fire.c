#include "roof_fire.h"

#include <math.h>

#include "fnv.h"
#include "hash.h"

#define TICK_STEPS 4 /* PERF: it is worked out 15 times a second, as the fire in the grass */
#define TICK_S (TICK_STEPS * SIM_DT_S)

/* The straw. TASTE: true thatch half a metre thick smoulders for a quarter of an hour; here all of
 * it goes some forty times as fast. */
#define UNEVEN 0.45f /* one cell catches so much sooner or later than the next */
#define COOLS_S 4.0f
#define WET_STOPS 0.5f /* as in the grass */
#define TOUCH_LIGHTS_S 0.7f
#define WIND_FELT_MOST_MPS 2.7f /* TASTE: thatch lies close, more wind drives the fire no faster */
#define SPARK_LIGHTS 0.12f /* the luck of one spark from below */
#define BURNS_S 22.0f      /* through all of its straw */
#define FLARES_UP_AT 0.07f /* of it: then its flames are at their highest, */
#define SINKS_FROM 0.45f   /* until here */
#define LOW 0.15f
#define DROWNED_BELOW 0.05f
#define DRIES_S 70.0f /* what was thrown on it, */
#define DRIES_HOT_S 28.0f /* and beside flames */

/* the walls */
#define WALL_CATCHES_AT 0.45f /* so much of the straw over it is gone */
#define WALL_NEAR_M 0.45f     /* its cells of the roof */
#define WALL_BURNS_S 17.0f
#define WALL_GONE 0.85f /* one walks through what is left of it */
#define BAY_LOOKS 3     /* places along it that are looked at */

/* the timbers */
#define TIMBER_BURNS_S 38.0f /* in the midst of flames */
#define SLIPS_PER_TICK 0.12f /* the luck that one with nothing to lean on goes at once */
#define TIMBER_LOOKS 5       /* places along it that are looked at */
#define CARRIES_M 0.75f      /* so far to either side the straw goes down with it, */
#define STRAW_LEFT 0.8f      /* unless so much is burnt */

/* the flames */
#define FLAME_M 2.5f
#define FLAMES_JOIN 0.8f      /* so much longer when many burn together */
#define JOINED_CELLS 120.0f
#define WALL_FLAME_M 1.0f

typedef struct {
    int32_t dcol, drow;
} Way;
static const Way WAYS[] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 1 }, { -1, 1 },
                            { -1, -1 }, { 1, -1 }, { 2, 1 }, { 1, 2 }, { -1, 2 }, { -2, 1 },
                            { -2, -1 }, { -1, -2 }, { 1, -2 }, { 2, -1 } };
enum { WAY_COUNT = sizeof WAYS / sizeof WAYS[0] };

static void burn_roof(RoofFires *fires, int32_t house, const RoofFireAround *around);
static float warmed_per_s(const RoofFire *roof, int32_t cell, Vec2 wind);
static void burn_straw(RoofFire *roof, int32_t cell, GrassFire *grass);
static void open_up(RoofFire *roof, int32_t cell, GrassFire *grass);
static void burn_wall(RoofFire *roof, int32_t cell, float soaked);
static void open_bays(RoofFire *roof);
static float soaked_at(const RoofCell *cell, const GrassFire *grass);
static bool is_over_wall(const RoofFire *roof, int32_t cell);
static void char_timbers(RoofFires *fires, int32_t house, GrassFire *grass);
static void let_fall(RoofFires *fires, int32_t house, int32_t timber, GrassFire *grass);
static void sum_up(RoofFire *roof);
static bool exists(const RoofFire *roof, int32_t col, int32_t row);

void roof_fires_step(RoofFires *fires, const RoofFireAround *around) {
    if (++fires->steps % TICK_STEPS != 0) {
        return;
    }
    fires->burning = 0;
    for (int32_t i = 0; i < around->village->house_count; i++) {
        if (fires->all[i].is_known) {
            burn_roof(fires, i, around);
            fires->burning += fires->all[i].burning > 0;
        }
    }
    roof_fires_radiate(fires, around, TICK_S);
}

void roof_fires_touch(RoofFires *fires, const RoofFireAround *around, Vec3 at, float dt_s) {
    for (int32_t i = 0; i < around->village->house_count; i++) {
        const House *house = &around->village->houses[i];
        const float over_m = at.z - house_roof_m(house, (Vec2){ at.x, at.y });
        if (house->kind != HOUSE_STORE && fabsf(over_m) < house->roof_thick_m) {
            RoofFire *roof = roof_fires_known(fires, around->village, i);
            const Vec2 on = plot_to_local(&house->walls, (Vec2){ at.x, at.y });
            const int32_t cell = roof_cell_at(roof, on);
            roof_cell_warm(roof, cell, (1 / TOUCH_LIGHTS_S + 1 / COOLS_S) * dt_s, around->wet);
        }
    }
}

void roof_fires_spark(RoofFires *fires, const RoofFireAround *around, int32_t house, Vec2 at_m) {
    if (hash_unit(house, 3, fires->steps) < SPARK_LIGHTS) {
        RoofFire *roof = roof_fires_known(fires, around->village, house);
        const int32_t cell = roof_cell_at(roof, plot_to_local(&roof->house.walls, at_m));
        roof_cell_warm(roof, cell, 1, around->wet);
    }
}

RoofFire *roof_fires_known(RoofFires *fires, const Village *village, int32_t house) {
    RoofFire *roof = &fires->all[house];
    if (!roof->is_known) {
        const House *of = &village->houses[house];
        const Vec2 half = of->walls.half_m;
        roof->house = *of;
        roof->cols = (int32_t)ceilf(2 * (half.x + of->eave_out_m) / ROOF_CELL_M);
        roof->rows = (int32_t)ceilf(2 * (half.y + of->eave_out_m) / ROOF_CELL_M);
        roof_frame_lay(roof);
        roof->is_known = true;
    }
    return roof;
}

static void burn_roof(RoofFires *fires, int32_t house, const RoofFireAround *around) {
    RoofFire *roof = &fires->all[house];
    const Vec2 at = roof->house.walls.at_m;
    const Vec2 blows = vec2_rot(wind_at_ref(around->wind, at.x, at.y), -roof->house.walls.turn_rad);
    const Vec2 wind = vec2_scale(blows, fminf(WIND_FELT_MOST_MPS / (vec2_len(blows) + 1e-3f), 1));
    float warmed[ROOF_CELLS]; /* all from the same moment */
    for (int32_t i = 0; i < ROOF_CELLS; i++) {
        const RoofCell *cell = &roof->cells[i];
        warmed[i] = roof->burning == 0 || cell->burns || cell->burnt >= 1
                        ? 0
                        : warmed_per_s(roof, i, wind);
    }
    for (int32_t i = 0; i < ROOF_CELLS; i++) {
        RoofCell *cell = &roof->cells[i];
        const float soaked = soaked_at(cell, around->grass);
        cell->wet = fmaxf(cell->wet - TICK_S / (roof->burning ? DRIES_HOT_S : DRIES_S), 0);
        if (cell->burns) {
            burn_straw(roof, i, around->grass);
        } else if (warmed[i] > 0) {
            const float uneven = 1 + UNEVEN * (2 * hash_unit(i, 4, roof->house.seed) - 1);
            roof_cell_warm(roof, i, warmed[i] * uneven * TICK_S, fmaxf(around->wet, soaked));
        } else {
            cell->heat = fmaxf(cell->heat - TICK_S / COOLS_S, 0);
        }
        if (cell->wall_burns || (cell->burns && cell->wall <= 0)) {
            burn_wall(roof, i, soaked);
        }
    }
    char_timbers(fires, house, around->grass);
    sum_up(roof);
    if (roof->burning > 0) {
        open_bays(roof);
    }
}

/* The fastest of its neighbours lights a cell, as in the grass. */
static float warmed_per_s(const RoofFire *roof, int32_t cell, Vec2 wind) {
    const int32_t col = cell % ROOF_COLS, row = cell / ROOF_COLS;
    float most = 0;
    for (int32_t i = 0; i < WAY_COUNT && exists(roof, col, row); i++) {
        const int32_t from_col = col - WAYS[i].dcol, from_row = row - WAYS[i].drow;
        const int32_t from = from_row * ROOF_COLS + from_col;
        if (!exists(roof, from_col, from_row) || roof->cells[from].flames <= 0) {
            continue;
        }
        const Vec2 there = roof_cell_middle(roof, from), here = roof_cell_middle(roof, cell);
        const Vec2 way = vec2_sub(here, there);
        const float far_m = vec2_len(way);
        const float slope =
            (roof_place(&roof->house, here).z - roof_place(&roof->house, there).z) / far_m;
        const float mps = grass_fire_front_mps(wind, vec2_scale(way, 1 / far_m), slope);
        most = fmaxf(most, mps / far_m);
    }
    return most;
}

void roof_cell_warm(RoofFire *roof, int32_t number, float heat, float wet) {
    RoofCell *cell = &roof->cells[number];
    cell->heat += heat * fmaxf(1 - wet / WET_STOPS, 0);
    if (cell->heat >= 1 && cell->burnt < 1) {
        cell->burns = roof->has_burnt = true;
    }
}

static void burn_straw(RoofFire *roof, int32_t number, GrassFire *grass) {
    RoofCell *cell = &roof->cells[number];
    const float dry = 1 - soaked_at(cell, grass);
    cell->burnt = fminf(cell->burnt + TICK_S * dry / BURNS_S, 1);
    const float high = lerpf(LOW, 1, smoothf(0.9f, SINKS_FROM, cell->burnt));
    cell->flames = high * smoothf(0, FLARES_UP_AT, cell->burnt) * dry * dry;
    if (cell->burnt >= 1) {
        open_up(roof, number, grass);
    } else if (dry * dry < DROWNED_BELOW) {
        cell->burns = false;
        cell->flames = cell->heat = 0;
    }
}

/* nothing is left of its straw: embers and ash lie on the floor of the house */
static void open_up(RoofFire *roof, int32_t number, GrassFire *grass) {
    RoofCell *cell = &roof->cells[number];
    cell->burnt = 1;
    cell->burns = false;
    cell->flames = cell->heat = 0;
    const Vec2 at = plot_to_world(&roof->house.walls, roof_cell_middle(roof, number));
    if (plot_gap(&roof->house.walls, at) < 0) {
        grass_fire_scorch(grass, at);
    }
}

/* by the rain, or by what was thrown there */
static float soaked_at(const RoofCell *cell, const GrassFire *grass) {
    return fmaxf(grass->soaked, cell->wet);
}

static void burn_wall(RoofFire *roof, int32_t number, float soaked) {
    RoofCell *cell = &roof->cells[number];
    if (!cell->wall_burns) {
        cell->wall_burns = cell->burnt > WALL_CATCHES_AT && is_over_wall(roof, number);
        return;
    }
    const float dry = 1 - soaked;
    cell->wall = fminf(cell->wall + TICK_S * dry / WALL_BURNS_S, 1);
    cell->wall_burns = cell->wall < 1 && dry * dry > DROWNED_BELOW;
}

static bool is_over_wall(const RoofFire *roof, int32_t cell) {
    const Vec2 at = roof_cell_middle(roof, cell), half = roof->house.walls.half_m;
    const float gap_x = fabsf(at.x) - half.x, gap_y = fabsf(at.y) - half.y;
    return fabsf(fmaxf(gap_x, gap_y)) < WALL_NEAR_M;
}

static void char_timbers(RoofFires *fires, int32_t house, GrassFire *grass) {
    RoofFire *roof = &fires->all[house];
    const float dry = 1 - grass->soaked;
    for (int32_t i = 0; i < roof->timber_count; i++) {
        RoofTimber *timber = &roof->timbers[i];
        if (timber->has_fallen) {
            continue;
        }
        float hot = 0;
        for (int32_t k = 0; k < TIMBER_LOOKS; k++) {
            const Vec3 on = vec3_lerp(timber->low, timber->high, (float)k / (TIMBER_LOOKS - 1));
            const RoofCell *over = &roof->cells[roof_cell_at(roof, (Vec2){ on.x, on.y })];
            hot += over->burns ? 1.0f / TIMBER_LOOKS : 0;
        }
        timber->burnt = fminf(timber->burnt + TICK_S * hot * dry / TIMBER_BURNS_S, 1);
        const bool is_let_down = timber->leans_on >= 0 &&
                                 roof->timbers[timber->leans_on].has_fallen &&
                                 hash_unit(i, 11, fires->steps) < SLIPS_PER_TICK;
        if (timber->burnt > timber->breaks_at || is_let_down) {
            let_fall(fires, house, i, grass);
        }
    }
}

/* and the straw on it with it */
static void let_fall(RoofFires *fires, int32_t house, int32_t number, GrassFire *grass) {
    RoofFire *roof = &fires->all[house];
    RoofTimber *timber = &roof->timbers[number];
    timber->has_fallen = true;
    bool with_straw = false;
    const Vec2 low = { timber->low.x, timber->low.y }, high = { timber->high.x, timber->high.y };
    const Vec2 by = vec2_sub(high, low);
    for (int32_t i = 0; i < ROOF_CELLS; i++) {
        const Vec2 off = vec2_sub(roof_cell_middle(roof, i), low);
        const float share = clampf(vec2_dot(off, by) / vec2_dot(by, by), 0, 1);
        if (vec2_len(vec2_sub(off, vec2_scale(by, share))) < CARRIES_M) {
            RoofCell *cell = &roof->cells[i];
            with_straw |= cell->burnt < STRAW_LEFT;
            open_up(roof, i, grass);
            cell->wall_burns |= cell->wall <= 0 && is_over_wall(roof, i);
        }
    }
    fires->falls[fires->fell++ % ROOF_FALLS] =
        (RoofFall){ house, number, with_straw, fires->steps };
}

static void sum_up(RoofFire *roof) {
    roof->burning = roof->open = 0;
    roof->flames = 0;
    Vec3 sum = { 0, 0, 0 };
    for (int32_t i = 0; i < ROOF_CELLS; i++) {
        const RoofCell *cell = &roof->cells[i];
        roof->burning += cell->burns + cell->wall_burns;
        roof->flames += cell->flames;
        roof->open += cell->burnt > STRAW_LEFT;
        if (cell->flames > 0) {
            const Vec3 at = roof_place(&roof->house, roof_cell_middle(roof, i));
            sum = vec3_add(sum, vec3_scale(at, cell->flames));
        }
    }
    if (roof->flames > 0) {
        roof->middle_m = vec3_scale(sum, 1 / roof->flames);
    }
}

/* boards, paper and doors go; plaster stays */
static void open_bays(RoofFire *roof) {
    for (int32_t wall = 0; wall < WALL_COUNT; wall++) {
        const bool is_end = wall == WALL_LEFT || wall == WALL_RIGHT;
        const int32_t bays = is_end ? roof->house.bays_y : roof->house.bays_x;
        for (int32_t bay = 0; bay < bays; bay++) {
            float gone = 0;
            for (int32_t i = 0; i < BAY_LOOKS; i++) {
                const float share = ((float)bay + ((float)i + 0.5f) / BAY_LOOKS) / (float)bays;
                const Vec2 at = house_wall_at(&roof->house, (HouseWall)wall, 2 * share - 1);
                gone += roof->cells[roof_cell_at(roof, at)].wall / BAY_LOOKS;
            }
            if (gone > WALL_GONE && roof->house.bay[wall][bay] != BAY_PLASTER) {
                roof->bays_open[wall] |= (uint8_t)(1u << bay);
            }
        }
    }
}

uint32_t roof_fires_hash(uint32_t hash, const RoofFires *fires) {
    for (int32_t i = 0; i < VILLAGE_BUILDINGS_MAX; i++) {
        for (int32_t k = 0; k < ROOF_CELLS && fires->all[i].has_burnt; k++) {
            const float now[] = { fires->all[i].cells[k].burnt, fires->all[i].cells[k].wall };
            hash = fnv1a_bytes(hash, now, sizeof now);
        }
    }
    return hash;
}

Vec2 roof_fires_way_off(const RoofFires *fires, Vec2 at_m, float reach_m) {
    Vec2 off = { 0, 0 };
    for (int32_t i = 0; i < VILLAGE_BUILDINGS_MAX && fires->burning > 0; i++) {
        const RoofFire *roof = &fires->all[i];
        if (roof->burning == 0) {
            continue;
        }
        const Vec2 half = roof->house.walls.half_m, at = plot_to_local(&roof->house.walls, at_m);
        const Vec2 near = { clampf(at.x, -half.x, half.x), clampf(at.y, -half.y, half.y) };
        const Vec2 way = vec2_sub(at_m, plot_to_world(&roof->house.walls, near));
        if (vec2_len(way) < reach_m) {
            reach_m = vec2_len(way);
            off = way;
        }
    }
    return off;
}

GrassFireHeat roof_fires_heat_at(const RoofFires *fires, Vec2 at_m) {
    GrassFireHeat most = { 0 };
    for (int32_t i = 0; i < VILLAGE_BUILDINGS_MAX && fires->burning > 0; i++) {
        const RoofFire *roof = &fires->all[i];
        const Vec2 way = vec2_sub(at_m, (Vec2){ roof->middle_m.x, roof->middle_m.y });
        const float up_m = roof->middle_m.z - roof->house.ground_m;
        const float seen_m2 = roof->flames * ROOF_CELL_M * FLAME_M;
        const float felt = grass_fire_felt(seen_m2, hypotf(vec2_len(way), up_m));
        if (felt > most.strong) {
            most = (GrassFireHeat){ felt, vec2_norm(way) };
        }
    }
    return most;
}

bool roof_fires_is_open(const RoofFires *fires, Vec2 at_m) {
    bool is_open = false;
    for (int32_t i = 0; i < VILLAGE_BUILDINGS_MAX && !is_open; i++) {
        const RoofFire *roof = &fires->all[i];
        is_open = roof->has_burnt && isfinite(house_roof_m(&roof->house, at_m)) &&
                  roof->cells[roof_cell_at(roof, plot_to_local(&roof->house.walls, at_m))].burnt >
                      STRAW_LEFT;
    }
    return is_open;
}

Vec2 roof_cell_middle(const RoofFire *roof, int32_t cell) {
    return (Vec2){ ((float)(cell % ROOF_COLS) + 0.5f - 0.5f * (float)roof->cols) * ROOF_CELL_M,
                   ((float)(cell / ROOF_COLS) + 0.5f - 0.5f * (float)roof->rows) * ROOF_CELL_M };
}

int32_t roof_cell_at(const RoofFire *roof, Vec2 at) {
    const float col = floorf(at.x / ROOF_CELL_M + 0.5f * (float)roof->cols);
    const float row = floorf(at.y / ROOF_CELL_M + 0.5f * (float)roof->rows);
    return (int32_t)clampf(row, 0, (float)(roof->rows - 1)) * ROOF_COLS +
           (int32_t)clampf(col, 0, (float)(roof->cols - 1));
}

static bool exists(const RoofFire *roof, int32_t col, int32_t row) {
    return col >= 0 && row >= 0 && col < roof->cols && row < roof->rows;
}

/* A cell at the edge has its middle a little outside: the roof goes on there as it slopes. */
Vec3 roof_place(const House *house, Vec2 at) {
    const Vec2 xy = plot_to_world(&house->walls, at);
    return (Vec3){ xy.x, xy.y, house_slopes_m(house, at) };
}

float roof_flame_m(const RoofFire *roof, int32_t number, bool is_wall) {
    const RoofCell *cell = &roof->cells[number];
    const float luck = 0.7f + 0.6f * hash_unit(number, 5, roof->house.seed);
    if (is_wall) {
        const float share = smoothf(0, 0.1f, cell->wall) * smoothf(1, 0.7f, cell->wall);
        return cell->wall_burns ? WALL_FLAME_M * luck * share : 0;
    }
    const float joined = 1 + FLAMES_JOIN * fminf(roof->flames / JOINED_CELLS, 1);
    return FLAME_M * joined * luck * cell->flames;
}
