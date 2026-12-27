#include "sim_grass_fire.h"

#define TOO_HOT_M 1.4f /* for her */
#define STEPS_OFF_MPS 1.6f
#define HORSE_FEARS_M 4.0f
#define CALM_BELOW 0.3f /* of its alarm: it is not on the run already */

static GrassFireAround around_of(Sim *sim);
static void catch_from_lanterns(Sim *sim);
static void keep_her_off(Sim *sim);
static void frighten_horse(Sim *sim);

void sim_grass_fire_step(Sim *sim) {
    const GrassFireAround around = around_of(sim);
    catch_from_lanterns(sim);
    grass_fire_step(&sim->grass_fire, &around);
    if (sim->grass_fire.burning > 0) {
        keep_her_off(sim);
        frighten_horse(sim);
    }
}

bool sim_light_grass(Sim *sim, Vec2 at_m) {
    const GrassFireAround around = around_of(sim);
    return grass_fire_light(&sim->grass_fire, &around, at_m);
}

static GrassFireAround around_of(Sim *sim) {
    return (GrassFireAround){ .terrain = &sim->terrain,
                              .wind = &sim->wind,
                              .puddles = &sim->puddles,
                              .fires = &sim->fires,
                              .grass = &sim->grass,
                              .rain_mm_h = sim->rain.rate_mm_h,
                              .has_snow = snow_lies(&sim->snow) };
}

/* The burning oil of a lantern runs out where it has just hit the ground. */
static void catch_from_lanterns(Sim *sim) {
    for (int32_t i = 0; i < wood_count(&sim->wood); i++) {
        const WoodPiece *piece = &sim->wood.pieces[i];
        if (piece->has_flame && piece->torn_steps == 1) {
            const Vec3 at = vec3_add(sim->wood.origin, piece->at);
            (void)sim_light_grass(sim, (Vec2){ at.x, at.y });
        }
    }
}

/* She backs away from flames that come near; a key held goes first. */
static void keep_her_off(Sim *sim) {
    if (sim->hero_entity == SIM_NO_HERO || ride_carries(&sim->ride)) {
        return;
    }
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    const Vec2 off = grass_fire_way_off(&sim->grass_fire, (Vec2){ her.x, her.y }, TOO_HOT_M);
    if (vec2_len(off) > 0) {
        hero_take_step(&sim->hero, off, STEPS_OFF_MPS);
    }
}

/* Alone it runs from flames; under her it only stops before them (horse_go.c). */
static void frighten_horse(Sim *sim) {
    Horse *horse = &sim->horse;
    if (!horse->is_there || horse->mood == HORSE_RIDDEN || horse->alarm > CALM_BELOW) {
        return;
    }
    const Vec2 off = grass_fire_way_off(&sim->grass_fire, horse_at(horse), HORSE_FEARS_M);
    if (vec2_len(off) > 0) {
        horse_frighten(horse, vec2_sub(horse_at(horse), off));
    }
}
