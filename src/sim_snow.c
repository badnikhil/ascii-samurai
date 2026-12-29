#include "sim_snow.h"

#include "fnv.h"
#include "snow_moved.h"

#define TENDS_STEPS 60
#define BURNT_H 14 /* a fire that burns when snow is just there has burnt all night */

/* A camp fire gives some 25 kW, a third of it as rays; from memory */
#define CAMP_RAYS_W 8000.0f
#define CAMP_WIDE_M 0.4f
#define FLAMES_UP_M 0.45f /* their middle over the embers */
#define THING_RAYS_W 9000.0f /* a thing of wood that burns as high as it can */
#define HOUSE_RAYS_W 60000.0f
#define WADES_FROM_M 0.20f /* over less she lifts her feet */
#define GRASS_PER_M 15.0f   /* TASTE */

static void warm_all(Sim *sim, float hours);

void sim_snow_step(Sim *sim, Vec2 centre_m) {
    const float hours = snow_hours(&sim->clock);
    const bool begins = sim->snow_roofs.begins != sim->snow.begins;
    snow_trees_step(&sim->snow_trees,
                    &(SnowTreesAround){ .trees = &sim->trees,
                                        .wood = &sim->wood,
                                        .arrows = &sim->arrows,
                                        .terrain = &sim->terrain,
                                        .wind = &sim->wind,
                                        .bell = &sim->bell.ring,
                                        .snow = &sim->snow,
                                        .air = &sim->snow_air,
                                        .centre_m = centre_m,
                                        .day_of_year = sim->clock.day_of_year });
    snow_roofs_step(&sim->snow_roofs, &(SnowRoofsAround){ .village = &sim->village,
                                                          .wood = &sim->wood,
                                                          .fires = &sim->roof_fires,
                                                          .terrain = &sim->terrain,
                                                          .snow = &sim->snow,
                                                          .air = &sim->snow_air,
                                                          .air_c = sim->atmosphere.temp_c,
                                                          .hours = hours });
    snow_air_step(&sim->snow_air, &sim->snow);
    if (snow_lies(&sim->snow) && (begins || sim->clock.step % TENDS_STEPS == 0)) {
        snow_moved_step(&sim->snow, begins ? 0 : hours * TENDS_STEPS);
        warm_all(sim, begins ? BURNT_H : hours * TENDS_STEPS);
    }
}

static void warm(Sim *sim, Vec2 at_m, float up_m, float watts, float hours) {
    const SnowWarmth flame = { at_m, up_m, watts };
    snow_moved_melt(&sim->snow, &flame, sim->atmosphere.temp_c, hours);
}

static void warm_all(Sim *sim, float hours) {
    for (int32_t i = 0; i < sim->fires.count; i++) {
        const Fire *fire = &sim->fires.all[i];
        const float size = fire->wide_m / CAMP_WIDE_M;
        if (!fire->is_out && fire->burns > 0) {
            warm(sim, (Vec2){ fire->at.x, fire->at.y }, fire->up_m + FLAMES_UP_M * size,
                 CAMP_RAYS_W * size * size * fire->burns, hours);
        }
    }
    for (int32_t i = 0; i < wood_count(&sim->wood); i++) {
        const WoodPiece *piece = &sim->wood.pieces[i];
        if (piece->fire.burns) {
            const Vec3 at = vec3_add(sim->wood.origin, piece->at);
            const float up_m = at.z - terrain_height(&sim->terrain, at.x, at.y);
            warm(sim, (Vec2){ at.x, at.y }, fmaxf(up_m, FLAMES_UP_M),
                 THING_RAYS_W * piece->fire.flames, hours);
        }
    }
    for (int32_t i = 0; i < sim->village.house_count && sim->roof_fires.burning > 0; i++) {
        const RoofFire *roof = &sim->roof_fires.all[i];
        for (int32_t k = 0; k < ROOF_CELLS && roof->burning > 0; k++) {
            if (roof->cells[k].burns) {
                const Vec3 at = roof_place(&roof->house, roof_cell_middle(roof, k));
                const Vec2 on = { at.x, at.y };
                snow_moved_bare_roof(&sim->snow, on, 1);
                warm(sim, on, 2, HOUSE_RAYS_W / (float)roof->burning, hours);
            }
        }
    }
}

float sim_snow_as_grass_m(const Sim *sim, Vec2 at_m) {
    const float deep_m =
        snow_lies(&sim->snow) ? snow_depth_m(&sim->snow, &sim->terrain, at_m) : 0;
    return GRASS_PER_M * fmaxf(deep_m - WADES_FROM_M, 0);
}

uint32_t sim_snow_hash(uint32_t hash, const Sim *sim) {
    const SnowAir *air = &sim->snow_air;
    const uint32_t made[] = { air->puffed, air->broke, sim->snow_roofs.slid };
    return air->puffed + air->broke > 0 ? fnv1a_bytes(hash, made, sizeof made) : hash;
}
