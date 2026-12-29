#include "sim_folk.h"

#include "bell_tower.h"
#include "sim_fireworks.h"
#include "sim_grass_fire.h"
#include "village_jars.h"
#include "village_posts.h"

VillagersAround sim_folk_around(Sim *sim) {
    const bool is_there = sim->hero_entity != SIM_NO_HERO;
    return (VillagersAround){
        .ground = { &sim->terrain, &sim->colliders },
        .bodies = &sim->bodies,
        .her = { .pos = is_there ? sim->world.ents[sim->hero_entity].pos : (Vec3){ 0, 0, 0 },
                 .is_there = is_there,
                 .stands = is_there && sim->gait.vigour < 0.1f,
                 .armed = is_there && (sim->sword.move != MOVE_SHEATHED || /* from a horse that comes fast too */
                                       (ride_carries(&sim->ride) && sim->horse.pace > HORSE_WALK)),
                 .bows = sim->bow.hold_s > 0 && sim->bow.depth > 0.3f },
        .walk = sim->folk_walk,
        .ways = &sim->ways,
        .village = &sim->village,
        .flames = sim_flames(sim),
        .water = &sim->thrown_water,
        .props_cut = sim->wood.props_cut,
        .festival = sim_festival(sim),
        .calendar_day = clock_calendar_day(&sim->clock),
        .rain_mm_h = sim->rain.rate_mm_h,
        .sun_z = sim->sky.sun_dir.z,
        .lamps = &sim->lamp_orders,
        .now_s = sim_time_s(sim),
        .dt_s = SIM_DT_S,
    };
}

bool sim_add_villager(Sim *sim, const VillagerSpawn *spawn) {
    const VillagersAround around = sim_folk_around(sim);
    return villagers_add(&sim->villagers, spawn, &around);
}

void sim_people_village(Sim *sim, int32_t most) {
    village_posts_place(&sim->village, sim_land(sim), &sim->colliders);
    village_jars_stand(&sim->village, sim_land(sim), &sim->trees, &sim->colliders);
    bell_tower_stand(&sim->bell, &(TowerSite){ &sim->village, sim_land(sim), &sim->trees,
                                               &sim->colliders, &sim->rain, &sim->grass });
    const Fireworks *shells = &sim->fireworks;
    const ShowPlace show = { shells->has_battery,
                             { shells->battery.x, shells->battery.y },
                             shells->people_m };
    village_ways_make(&sim->ways, &sim->village, sim_land(sim), &sim->colliders, &sim->bell, &show);
    for (int32_t i = 0, count = 0; i < sim->village.house_count && count < most; i++) {
        const int32_t home = village_spot_of(&sim->ways, SPOT_HOME, i, 0);
        if (home < 0) {
            continue;
        }
        const VillagerSpawn one = { .kind = (VillagerKind)(count % VILLAGER_KINDS),
                                    .at_m = sim->ways.spot[home].at_m,
                                    .house = i + 1 };
        count += sim_add_villager(sim, &one);
    }
}
