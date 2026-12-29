#include "sim_grass_fire.h"

#include "sim_roof_fire.h"
#include "sim_village_fire.h"

/* a step off the heat, and a spring back from flames at her feet */
#define STEP_OFF_M 0.35f
#define SPRING_OFF_M 0.9f
#define STEPS_OFF_MPS 1.1f
#define SPRINGS_OFF_MPS 2.8f
#define HORSE_FEARS_M 4.0f
#define RIDDEN_FEARS_M 2.8f /* as BACKS_FROM_FIRE_M in horse_go.c */
#define CALM_BELOW 0.3f /* of its alarm: it is not on the run already */

static GrassFireAround around_of(Sim *sim);
static void catch_from_lanterns(Sim *sim);
static void warm_her(Sim *sim);
static void frighten_horse(Sim *sim);

void sim_grass_fire_step(Sim *sim) {
    const GrassFireAround around = around_of(sim);
    catch_from_lanterns(sim);
    grass_fire_step(&sim->grass_fire, &around);
    const BannerFireAround banners = { &sim->village, &sim->terrain, sim_flames(sim) };
    banner_fires_step(&sim->banner_fires, &banners, SIM_DT_S);
    sim_roof_fire_step(sim);
    sim_village_fire_step(sim);
    if (sim->hero_entity != SIM_NO_HERO) {
        warm_her(sim);
    }
    frighten_horse(sim);
}

bool sim_light_grass(Sim *sim, Vec2 at_m, bool with_oil) {
    const GrassFireAround around = around_of(sim);
    return grass_fire_light(&sim->grass_fire, &around, at_m, with_oil);
}

Flames sim_flames(const Sim *sim) {
    return (Flames){ .grass = &sim->grass_fire,
                     .wood = &sim->wood,
                     .banners = &sim->banner_fires,
                     .roofs = &sim->roof_fires,
                     .wind_mps = sim->wind.mean_mps };
}

static GrassFireAround around_of(Sim *sim) {
    return (GrassFireAround){ .terrain = &sim->terrain,
                              .wind = &sim->wind,
                              .puddles = &sim->puddles,
                              .fires = &sim->fires,
                              .grass = &sim->grass,
                              .rain_mm_h = sim->rain.rate_mm_h,
                              .has_snow = snow_lies(&sim->snow),
                              .things_burn = sim->wood.burning + sim->banner_fires.burning +
                                                 sim->roof_fires.burning > 0 };
}

/* The burning oil of a lantern splashes out where it has just hit the ground, and on away from her
 * whose cut sent it there. */
static void catch_from_lanterns(Sim *sim) {
    static const Vec2 SPLASHES_M[] = {
        { 0, 0 }, { 0.5f, 0 }, { 1, 0 }, { 0.5f, 0.5f }, { 0.5f, -0.5f }
    };
    const Vec3 her = sim->hero_entity == SIM_NO_HERO ? (Vec3){ 0, 0, 0 }
                                                     : sim->world.ents[sim->hero_entity].pos;
    for (int32_t i = 0; i < wood_count(&sim->wood); i++) {
        const WoodPiece *piece = &sim->wood.pieces[i];
        const Vec3 at = vec3_add(sim->wood.origin, piece->at);
        const bool has_landed = piece->has_flame && piece->torn_steps == 1;
        const float way_rad = atan2f(at.y - her.y, at.x - her.x);
        for (size_t k = 0; has_landed && k < sizeof SPLASHES_M / sizeof SPLASHES_M[0]; k++) {
            const Vec2 splash_m = vec2_rot(SPLASHES_M[k], way_rad);
            (void)sim_light_grass(sim, vec2_add((Vec2){ at.x, at.y }, splash_m), true);
        }
    }
}

/* She backs away from flames as they get too hot; a key held goes first. */
static void warm_her(Sim *sim) {
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    const Flames flames = sim_flames(sim);
    const GrassFireHeat heat = flames_heat_at(&flames, (Vec2){ her.x, her.y });
    const bool on_foot = !ride_carries(&sim->ride);
    const bool may = on_foot && !sim->swim.floats;
    hero_shy_feel(&sim->shy, heat, sim->rain.rate_mm_h, may, sim->rain_call.is_raised, her,
                  SIM_DT_S);
    const bool stands_firm = sim->sword.move == MOVE_RAISED; /* the fire does not move her now */
    if (heat.strong > 1 && on_foot && !stands_firm) {
        const float springs = fminf(heat.strong - 1, 1);
        hero_take_step(&sim->hero,
                       vec2_scale(heat.way, lerpf(STEP_OFF_M, SPRING_OFF_M, springs)),
                       lerpf(STEPS_OFF_MPS, SPRINGS_OFF_MPS, springs));
    }
}

/* Alone it runs from flames; under her it snorts and steps back from them (horse_go.c). */
static void frighten_horse(Sim *sim) {
    Horse *horse = &sim->horse;
    const bool is_ridden = horse->mood == HORSE_RIDDEN;
    const bool is_climbed_on = ride_carries(&sim->ride) && !is_ridden; /* then it stands still */
    if (!horse->is_there || is_climbed_on || horse->alarm > CALM_BELOW) {
        return;
    }
    const float fears_m = is_ridden ? RIDDEN_FEARS_M : HORSE_FEARS_M;
    const Flames flames = sim_flames(sim);
    const Vec2 off = flames_way_off(&flames, horse_at(horse), fears_m);
    if (vec2_len(off) > 0) {
        horse_frighten(horse, vec2_sub(horse_at(horse), off));
    }
}
