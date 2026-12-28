/* How fire gets from a burning house to the next one, by what its flames radiate (what it throws up
 * is in fire_brands.h), and water that people throw on a roof. */
#include <math.h>

#include "hash.h"
#include "roof_fire.h"

/* Both from memory: a wall of flames sends out some 75 kW/m2, and dry stuff under flying sparks
 * catches from 12.5 kW/m2 on. */
#define FLAMES_KW_M2 75.0f
#define LIGHTS_KW_M2 12.5f
#define LIGHTS_S 5.0f /* at twice as much. TASTE: as fast as the straw burns */
#define COOLS_S 4.0f  /* as in roof_fire.c */
#define FLAMES_HIGH_M 2.5f /* as roof_flame_m */
#define LEANS_S 0.35f /* the wind takes the middle of the flames so far with it */
#define NEAREST_M 1.0f
#define ASIDE_M 1.5f /* the places that are warmed lie so far round the nearest one */

/* from memory: thatch that burns is out with some 4 litres on a square metre */
#define DROWNS_KG_M2 4.0f
#define GLOWS_LEAST 0.6f /* also where the flames are low, or have just gone out */

/* The flames as one upright sheet, as broad as the ground that they cover: a small body far off. */
float roof_fire_radiates(const RoofFire *roof, Vec2 wind_mps, Vec3 at) {
    const float broad_m = sqrtf(roof->flames) * ROOF_CELL_M;
    const Vec2 lean = vec2_scale(wind_mps, LEANS_S);
    const Vec3 from = { roof->middle_m.x + lean.x, roof->middle_m.y + lean.y,
                        roof->middle_m.z + 0.5f * FLAMES_HIGH_M };
    const float far_m = fmaxf(vec3_len(vec3_sub(at, from)), NEAREST_M);
    return fminf(broad_m * FLAMES_HIGH_M / (PI_F * far_m * far_m), 1) * FLAMES_KW_M2;
}

/* the place of its roof that is nearest to there, on its axes */
static Vec2 nearest_on_roof(const House *house, Vec3 to) {
    const Vec2 half = { house->walls.half_m.x + house->eave_out_m,
                        house->walls.half_m.y + house->eave_out_m };
    const Vec2 at = plot_to_local(&house->walls, (Vec2){ to.x, to.y });
    return (Vec2){ clampf(at.x, -half.x, half.x), clampf(at.y, -half.y, half.y) };
}

void roof_fires_radiate(RoofFires *fires, const RoofFireAround *around, float dt_s) {
    const Village *village = around->village;
    for (int32_t i = 0; i < village->house_count; i++) {
        const RoofFire *burns = &fires->all[i];
        for (int32_t k = 0; k < village->house_count && burns->flames > 0; k++) {
            const House *house = &village->houses[k];
            const Vec2 near = nearest_on_roof(house, burns->middle_m);
            if (k == i || house->kind == HOUSE_STORE ||
                roof_fire_radiates(burns, around->wind->mean_mps, roof_place(house, near)) <
                    LIGHTS_KW_M2) {
                continue;
            }
            RoofFire *roof = roof_fires_known(fires, village, k);
            const Vec2 aside = {
                ASIDE_M * (2 * hash_unit(k, 15, fires->steps) - 1),
                ASIDE_M * (2 * hash_unit(k, 16, fires->steps) - 1)
            };
            const int32_t cell = roof_cell_at(roof, vec2_add(near, aside));
            const Vec3 at = roof_place(house, roof_cell_middle(roof, cell));
            const float over =
                roof_fire_radiates(burns, around->wind->mean_mps, at) / LIGHTS_KW_M2 - 1;
            if (over > 0) {
                /* one of so many cells has its turn in each tick */
                const float cells = 4 * ASIDE_M * ASIDE_M / (ROOF_CELL_M * ROOF_CELL_M);
                roof_cell_warm(roof, cell, (over / LIGHTS_S + 1 / COOLS_S) * dt_s * cells,
                               around->wet);
            }
        }
    }
}

float roof_fires_douse(RoofFires *fires, const RoofFireAround *around, Vec3 at, float kg) {
    float hot = 0;
    for (int32_t i = 0; i < around->village->house_count; i++) {
        const House *house = &around->village->houses[i];
        if (isfinite(house_roof_m(house, (Vec2){ at.x, at.y }))) {
            RoofFire *roof = roof_fires_known(fires, around->village, i);
            const Vec2 on = plot_to_local(&house->walls, (Vec2){ at.x, at.y });
            RoofCell *cell = &roof->cells[roof_cell_at(roof, on)];
            const bool was_hot = cell->burns || (cell->wet > 0 && cell->burnt > 0.02f);
            cell->wet = fminf(cell->wet + kg / (DROWNS_KG_M2 * ROOF_CELL_M * ROOF_CELL_M), 1);
            hot = fmaxf(hot, was_hot ? fmaxf(cell->flames, GLOWS_LEAST) : 0);
        }
    }
    return hot;
}

float roof_fire_wet_at(const RoofFire *roof, Vec2 at_m) {
    return roof->is_known
               ? roof->cells[roof_cell_at(roof, plot_to_local(&roof->house.walls, at_m))].wet
               : 0;
}

float roof_fire_lost(const RoofFire *roof) {
    int32_t lost = 0;
    for (int32_t i = 0; i < ROOF_CELLS && roof->has_burnt; i++) {
        lost += roof->cells[i].burns || roof->cells[i].burnt >= 1;
    }
    return roof->has_burnt ? (float)lost / (float)(roof->cols * roof->rows) : 0;
}

float roof_fires_cover_m(const RoofFires *fires, const Village *village, Vec2 at_m) {
    float top_m = -INFINITY;
    for (int32_t i = 0; i < village->house_count; i++) {
        top_m = fmaxf(top_m, house_roof_m(&village->houses[i], at_m));
    }
    return isfinite(top_m) && roof_fires_is_open(fires, at_m) ? -INFINITY : top_m;
}

int32_t roof_fires_house_at(const Village *village, Vec2 at_m) {
    int32_t under = -1;
    for (int32_t i = 0; i < village->house_count; i++) {
        under = isfinite(house_roof_m(&village->houses[i], at_m)) ? i : under;
    }
    return under;
}

int32_t roof_fires_open(const RoofFires *fires) {
    int32_t open = 0;
    for (int32_t i = 0; i < VILLAGE_BUILDINGS_MAX; i++) {
        open += fires->all[i].open;
    }
    return open;
}
