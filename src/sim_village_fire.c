#include "sim_village_fire.h"

#include "hash.h"
#include "sim_grass_fire.h"
#include "sim_roof_fire.h"
#include "sim_splash.h"

#define LIGHTS_GRASS 0.03f /* the luck of a brand that comes down in it still burning */
#define HISSES_EVERY 14    /* steps: a pail on flames is one long hiss, not twenty */

static void open_walls(Sim *sim);

void sim_village_fire_step(Sim *sim) {
    const RoofFireAround around = sim_roof_around(sim);
    FireBrands *brands = &sim->fire_brands;
    ThrownWater *water = &sim->thrown_water;
    const uint32_t step = sim->clock.step;
    fire_brands_step(brands, &sim->roof_fires, &around, &sim->terrain, SIM_DT_S);
    if (brands->fell && hash_unit((int32_t)step, 24, sim->seed) < LIGHTS_GRASS) {
        (void)sim_light_grass(sim, brands->fell_at, false);
    }
    thrown_water_step(water, &sim->roof_fires, &around, &sim->terrain, SIM_DT_S);
    if (water->hisses && step % HISSES_EVERY == 0) {
        sim_splash_hiss(sim, water->hissed_at);
    }
    open_walls(sim);
}

static void open_walls(Sim *sim) {
    for (int32_t i = 0; i < sim->village.house_count; i++) {
        const RoofFire *roof = &sim->roof_fires.all[i];
        for (int32_t wall = 0; wall < WALL_COUNT && roof->has_burnt; wall++) {
            uint8_t *known = &sim->walls_open[i][wall];
            for (int32_t bay = 0; bay < HOUSE_BAYS_MAX; bay++) {
                if ((roof->bays_open[wall] & ~*known) >> bay & 1) {
                    village_open_bay(&sim->village, &roof->house, (HouseWall)wall, bay,
                                     &sim->colliders);
                }
            }
            *known = roof->bays_open[wall];
        }
    }
}
