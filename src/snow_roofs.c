#include "snow_roofs.h"

#include <math.h>
#include <string.h>

#include "hash.h"
#include "physics_constants.h"
#include "roof_fire.h"
#include "snow_moved.h"
#include "wood.h"

#define LOT_WIDE_M 2.9f
#define LOT_SLIDES 0.84f /* of its breadth: a strip stays between two of them */

/* What it can bear before it lets go: the pull of its weight along the slope, N for each m2 of it.
 * Estimated: 15 mm of water, a night's snow, pull with some 100 on a slope of 45 degrees. */
#define HOLDS_LEAST_PA 118.0f
#define HOLDS_MOST_PA 360.0f
#define TILES_HOLD 0.6f /* of what straw does */
#define WET_HOLDS 0.5f  /* over a hearth, or as it thaws */
#define SHAKES_PA 4.0f  /* for each kg m/s that hits the ground a metre off; it dies with 1/m */
#define SHAKEN_WITHIN_M 16.0f
#define GRIPS 0.30f     /* friction of wet snow on straw, once it moves; estimated */
#define CRACKS_S 0.9f
#define THROWN_S 0.25f /* the same, of what is shaken off at once */
#define CREEPS_MPS 0.12f /* as it cracks */

#define ROW_M 0.42f /* it breaks up into lumps of this size at the eaves */
#define ACROSS_M 0.46f
#define LUMP_FALLS_ASIDE_MPS 0.35f
#define ASKED_STEPS 60 /* and all of these seconds are done at once */
#define HEARTH_AHEAD 0.45f /* of the half depth of the walls */
#define HEARTH_NIGHT_H 30 /* it has burnt so long when snow that is held begins */
/* of the lots that are bare when a held snowfall begins, cold and near the thaw */
#define SLID_COLD 0.12f
#define SLID_MILD 0.40f

static void begin(SnowRoofs *roofs, const SnowRoofsAround *around);
static void ask_all(SnowRoofs *roofs, const SnowRoofsAround *around, const WoodKnock *knock);
static bool is_burnt(const SnowRoofsAround *around, const RoofSlab *lot);
static float pull_pa(const Snow *snow, const RoofLotPlace *place, float left);
static float holds_pa(const SnowRoofsAround *around, const RoofSlab *lot);
static bool let_go(SnowRoofs *roofs, Snow *snow, const RoofSlab *lot);
static void slide(RoofSlab *slab, const SnowRoofsAround *around);
static void break_row(const RoofSlab *slab, const SnowRoofsAround *around);
static void bake(const RoofSlab *slab, Snow *snow);
static Vec2 hearth_of(const House *house);

int32_t snow_roof_lots(const House *house) {
    const float half_m = house->walls.half_m.x + house->eave_out_m - house->gable_in_m;
    return (int32_t)clampf(2 * half_m / LOT_WIDE_M, 1, ROOF_LOTS);
}

RoofLotPlace snow_roof_lot(const House *house, int32_t side, int32_t lot) {
    const float half_m = house->walls.half_m.x + house->eave_out_m - house->gable_in_m;
    const float deep_m = house->walls.half_m.y + house->eave_out_m, turn = side == 0 ? 1 : -1;
    const float wide_m = 2 * half_m / (float)snow_roof_lots(house);
    const Vec2 eave = { -half_m + ((float)lot + 0.5f) * wide_m, -turn * deep_m };
    return (RoofLotPlace){
        .eave_m = plot_to_world(&house->walls, eave),
        .along = vec2_rot((Vec2){ 1, 0 }, house->walls.turn_rad),
        .up = vec2_rot((Vec2){ 0, turn }, house->walls.turn_rad),
        .half_m = 0.5f * LOT_SLIDES * wide_m,
        .deep_m = deep_m,
        .rise = house->roof_rise,
        .eave_z_m = house_slopes_m(house, eave),
    };
}

/* under the smoke of add_roof in village_house.c, and so far before the ridge that the fire warms the
 * front slope */
static Vec2 hearth_of(const House *house) {
    const float half_m = house->walls.half_m.x + house->eave_out_m - house->gable_in_m;
    return plot_to_world(&house->walls, (Vec2){ (house->door ? 1 : -1) * 0.5f * half_m,
                                                  -HEARTH_AHEAD * house->walls.half_m.y });
}

void snow_roofs_step(SnowRoofs *roofs, const SnowRoofsAround *around) {
    const Village *village = around->village;
    const Wood *wood = around->wood;
    roofs->steps++;
    if (roofs->begins != around->snow->begins) {
        begin(roofs, around);
    }
    if (!snow_lies(around->snow) || !village->is_there) {
        roofs->heard_knock = wood->knocked;
        return;
    }
    for (uint32_t i = 0; i < snow_air_kept(roofs->slid, ROOF_SLABS); i++) {
        slide(&roofs->slabs[i], around);
    }
    if (wood->knocked - roofs->heard_knock > WOOD_KNOCKS) {
        roofs->heard_knock = wood->knocked - WOOD_KNOCKS;
    }
    for (; roofs->heard_knock != wood->knocked; roofs->heard_knock++) {
        const WoodKnock *knock = &wood->knocks[roofs->heard_knock % WOOD_KNOCKS];
        if (knock->kind == WOOD_CROWN || knock->kind == WOOD_THUD) {
            ask_all(roofs, around, knock);
        }
    }
    if (roofs->steps % ASKED_STEPS != 0) {
        return;
    }
    const float hours = around->hours * ASKED_STEPS;
    const float fell = around->snow->rate_mm_h * hours / fmaxf(around->snow->lying_mm[0], 1);
    for (int32_t i = 0; i < village->house_count; i++) {
        for (int32_t lot = 0; lot < ROOF_SIDES * ROOF_LOTS; lot++) {
            float *left = &roofs->weight_left[i][lot / ROOF_LOTS][lot % ROOF_LOTS];
            *left = fminf(*left + fell, 1);
        }
        if (village->houses[i].has_smoke) {
            snow_moved_melt_roof(around->snow, hearth_of(&village->houses[i]), around->air_c,
                                 hours);
        }
    }
    for (uint32_t i = 0; i < snow_air_kept(roofs->slid, ROOF_SLABS); i++) {
        roofs->slabs[i].bare = fmaxf(roofs->slabs[i].bare - fell, 0);
    }
    ask_all(roofs, around, NULL);
}

/* Snow that is just there has lain a night: some lots are bare, and heaps lie under them. */
static void begin(SnowRoofs *roofs, const SnowRoofsAround *around) {
    const Village *village = around->village;
    *roofs = (SnowRoofs){ .begins = around->snow->begins, .heard_knock = around->wood->knocked };
    for (int32_t i = 0; i < village->house_count; i++) {
        for (int32_t k = 0; k < ROOF_SIDES * ROOF_LOTS; k++) {
            roofs->weight_left[i][k / ROOF_LOTS][k % ROOF_LOTS] = 1;
        }
    }
    if (!snow_lies(around->snow) || !village->is_there) {
        return;
    }
    const float slid = lerpf(SLID_COLD, SLID_MILD, around->snow->wetness);
    for (int32_t i = 0; i < village->house_count; i++) {
        const House *house = &village->houses[i];
        for (int32_t k = 0; k < ROOF_SIDES * snow_roof_lots(house); k++) {
            const int32_t side = k % ROOF_SIDES, lot = k / ROOF_SIDES;
            if (hash_unit(k, 7, house->seed) > slid) {
                continue;
            }
            const RoofSlab gone = { .place = snow_roof_lot(house, side, lot), .bare = 1 };
            roofs->weight_left[i][side][lot] = 0;
            bake(&gone, around->snow);
            const float thick_m = snow_open_depth_m(around->snow, 1);
            const float m3 = 2 * gone.place.half_m * snow_slab_slope_m(&gone) * thick_m;
            enum { HEAPS = 4 };
            for (int32_t n = 0; n < HEAPS; n++) {
                const float aside_m = (((float)n + 0.5f) / HEAPS * 2 - 1) * gone.place.half_m;
                Vec2 at = vec2_add(gone.place.eave_m, vec2_scale(gone.place.along, aside_m));
                at = vec2_sub(at, vec2_scale(gone.place.up, 0.5f));
                snow_moved_pile(around->snow, at, 0.5f * m3 / HEAPS, 0.6f);
            }
        }
        if (house->has_smoke) {
            snow_moved_melt_roof(around->snow, hearth_of(house), around->air_c, HEARTH_NIGHT_H);
        }
    }
}

/* does one of them let go now? knock: something has crashed down, or NULL */
static void ask_all(SnowRoofs *roofs, const SnowRoofsAround *around, const WoodKnock *knock) {
    const Village *village = around->village;
    for (int32_t i = 0; i < village->house_count; i++) {
        const House *house = &village->houses[i];
        for (int32_t k = 0; k < ROOF_SIDES * snow_roof_lots(house); k++) {
            const RoofSlab lot = { .place = snow_roof_lot(house, k % ROOF_SIDES, k / ROOF_SIDES),
                                   .house = i,
                                   .side = k % ROOF_SIDES,
                                   .lot = k / ROOF_SIDES };
            float *weight_left = &roofs->weight_left[i][lot.side][lot.lot];
            *weight_left = is_burnt(around, &lot) ? 0 : *weight_left;
            const float left = *weight_left;
            float pull = pull_pa(around->snow, &lot.place, left);
            if (knock) {
                const Vec2 at = { knock->at_m.x, knock->at_m.y };
                const float far_m = vec2_len(vec2_sub(at, lot.place.eave_m));
                pull += far_m < SHAKEN_WITHIN_M && left > 0.5f
                            ? SHAKES_PA * knock->hard / fmaxf(far_m, 1)
                            : 0;
            }
            if (left > 0.5f && pull > holds_pa(around, &lot) &&
                let_go(roofs, around->snow, &lot)) {
                *weight_left = 0;
            }
        }
    }
}

/* its middle is alight, or gone: the snow has melted, and none lies on a hole */
static bool is_burnt(const SnowRoofsAround *around, const RoofSlab *lot) {
    const RoofFire *roof = &around->fires->all[lot->house];
    if (!roof->has_burnt) {
        return false;
    }
    const RoofLotPlace *place = &lot->place;
    const Vec2 middle = vec2_add(place->eave_m, vec2_scale(place->up, 0.5f * place->deep_m));
    const RoofCell *cell =
        &roof->cells[roof_cell_at(roof, plot_to_local(&roof->house.walls, middle))];
    return cell->burns || cell->burnt > 0;
}

static float pull_pa(const Snow *snow, const RoofLotPlace *place, float left) {
    const float slope = 1 / sqrtf(1 + place->rise * place->rise); /* the cosine */
    const float faces =
        fmaxf(slope * SNOW_SUN_UP + place->rise * slope * place->up.y * SNOW_SUN_NORTH, 0);
    const float kg_m2 =
        snow_open_depth_m(snow, faces / SNOW_SUN_UP) * snow->kg_per_m3 * left;
    return kg_m2 * GRAVITY_MPS2 * place->rise * slope;
}

static float holds_pa(const SnowRoofsAround *around, const RoofSlab *lot) {
    const House *house = &around->village->houses[lot->house];
    const float own = hash_unit(lot->side * ROOF_LOTS + lot->lot, 12, house->seed);
    const Vec2 off = vec2_sub(hearth_of(house), lot->place.eave_m);
    const bool is_warm =
        house->has_smoke && fabsf(vec2_dot(off, lot->place.along)) < lot->place.half_m;
    return lerpf(HOLDS_LEAST_PA, HOLDS_MOST_PA, own) *
           (house->kind == HOUSE_STORE ? TILES_HOLD : 1) *
           (is_warm || around->air_c > 0 ? WET_HOLDS + 0.2f : 1);
}

/* false: so many at once, this one has to wait */
static bool let_go(SnowRoofs *roofs, Snow *snow, const RoofSlab *lot) {
    RoofSlab *slab = &roofs->slabs[roofs->slid % ROOF_SLABS];
    if (roofs->slid >= ROOF_SLABS) {
        if (slab->down_m < snow_slab_slope_m(slab)) {
            return false;
        }
        bake(slab, snow);
    }
    *slab = *lot;
    slab->waits_s = CRACKS_S;
    slab->bare = 1;
    slab->thick_m = pull_pa(snow, &lot->place, 1) * sqrtf(1 + lot->place.rise * lot->place.rise) /
                    (GRAVITY_MPS2 * lot->place.rise * snow->kg_per_m3);
    roofs->slid++;
    return true;
}

bool snow_roofs_throw(SnowRoofs *roofs, Snow *snow, const RoofLotPlace *slope, int32_t side) {
    const bool goes = let_go(roofs, snow, &(RoofSlab){ .place = *slope, .house = -1, .side = side });
    if (goes) {
        roofs->slabs[(roofs->slid - 1) % ROOF_SLABS].waits_s = THROWN_S;
    }
    return goes;
}

static void slide(RoofSlab *slab, const SnowRoofsAround *around) {
    const float whole_m = snow_slab_slope_m(slab);
    if (slab->down_m >= whole_m) {
        return;
    }
    const float rise = slab->place.rise, slope = 1 / sqrtf(1 + rise * rise);
    if (slab->waits_s > 0) {
        slab->waits_s -= SIM_DT_S;
        slab->mps = CREEPS_MPS;
    } else {
        slab->mps += GRAVITY_MPS2 * slope * (rise - GRIPS) * SIM_DT_S;
    }
    slab->down_m += slab->mps * SIM_DT_S;
    while ((float)slab->rows_off * ROW_M < fminf(slab->down_m, whole_m)) {
        break_row(slab, around);
        slab->rows_off++;
    }
}

/* the lowest row goes over the edge with the speed it has */
static void break_row(const RoofSlab *slab, const SnowRoofsAround *around) {
    const RoofLotPlace *place = &slab->place;
    const int32_t count = (int32_t)(2 * place->half_m / ACROSS_M);
    const float slope = 1 / sqrtf(1 + place->rise * place->rise);
    for (int32_t i = 0; i < count; i++) {
        const uint32_t seed = hash2_u32(i, slab->rows_off, (uint32_t)(slab->lot + 7 * slab->house));
        const float own = unit_from_u32(seed), other = unit_from_u32(hash_u32(seed));
        const float aside_m = ((float)i + 0.2f + 0.6f * own) / (float)count * 2 - 1;
        const Vec2 at = vec2_add(place->eave_m, vec2_scale(place->along, aside_m * place->half_m));
        const Vec2 out = vec2_add(
            vec2_scale(place->up, -slab->mps * slope),
            vec2_scale(place->along, LUMP_FALLS_ASIDE_MPS * (2 * other - 1)));
        const float down_mps = slab->mps * slope * place->rise * (0.7f + 0.3f * other);
        const Vec2 lands = vec2_add(at, vec2_scale(out, 0.5f));
        const float z = place->eave_z_m + 0.5f * slab->thick_m;
        snow_air_lump(around->air,
                      (SnowLump){ .at = { at.x, at.y, z },
                                  .mps = { out.x, out.y, -down_mps },
                                  .half_m = { 0.5f * ACROSS_M * (0.75f + 0.5f * own),
                                              0.5f * ROW_M * (0.8f + 0.4f * other),
                                              0.5f * slab->thick_m * (0.9f + 0.5f * own) },
                                  .ground_m = terrain_height(around->terrain, lands.x, lands.y) +
                                              snow_depth_m(around->snow, around->terrain, lands),
                                  .seed = seed });
    }
    const Vec2 out = vec2_scale(place->up, -0.6f * slab->mps * slope);
    snow_air_puff(around->air,
                  (SnowPuff){ .at = { place->eave_m.x, place->eave_m.y, place->eave_z_m },
                              .mps = { out.x, out.y, 0 },
                              .ground_m = terrain_height(around->terrain, place->eave_m.x,
                                                         place->eave_m.y),
                              .share = 0.35f,
                              .wide_m = place->half_m });
}

/* from now on the map of the houses knows that it is bare */
static void bake(const RoofSlab *slab, Snow *snow) {
    const RoofLotPlace *place = &slab->place;
    const float step_m = 0.5f * SNOW_SHELTER_CELL_M;
    for (float up_m = 0; up_m < place->deep_m; up_m += step_m) {
        for (float aside_m = -place->half_m; aside_m < place->half_m; aside_m += step_m) {
            const Vec2 at = vec2_add(place->eave_m, vec2_add(vec2_scale(place->along, aside_m),
                                                             vec2_scale(place->up, up_m)));
            snow_moved_bare_roof(snow, at, slab->bare);
        }
    }
}
