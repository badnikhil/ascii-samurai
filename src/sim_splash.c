#include "sim_splash.h"

#include "river_flow.h"

/* TASTE: so heavy and so fast is as hard as her foot at a run */
#define FOOT_KG 3.0f
#define FOOT_MPS 3.0f
#define FASTEST_MPS 10.0f /* an arrow is faster, but goes in and leaves the water where it is */
#define LEAST_HARD 0.04f

/* the surface over a place, of a river, a pond or a puddle */
static bool find_surface(const Sim *sim, Vec2 at, float *out_m) {
    const float water_m = skim_water_at_m(sim, at);
    const bool in_puddle = puddles_depth_mm(&sim->puddles, at) >= PUDDLES_DEEP_MM;
    *out_m = water_m > SKIM_NO_WATER ? water_m : terrain_height(&sim->terrain, at.x, at.y);
    return water_m > SKIM_NO_WATER || in_puddle;
}

static void add_mark(Sim *sim, SwimMark mark) {
    sim->swim.marks[sim->swim.marked++ % SWIM_MARKS] = mark;
}

bool sim_splash(Sim *sim, const Splash *splash) {
    const Vec2 at = { splash->at.x, splash->at.y };
    float surface_m;
    if (!find_surface(sim, at, &surface_m)) {
        return false;
    }
    const float hard =
        fminf(splash->mps, FASTEST_MPS) / FOOT_MPS * sqrtf(splash->kg / FOOT_KG);
    const bool flows = sim->biomes.biome && skim_water_at_m(sim, at) > SKIM_NO_WATER;
    if (hard > LEAST_HARD) {
        add_mark(sim, (SwimMark){ .kind = SWIM_THING,
                                  .at = { at.x, at.y, surface_m },
                                  .flow_mps = flows ? river_flow_near(&sim->terrain, at)
                                                    : (Vec2){ 0, 0 },
                                  .hard = fminf(hard, SPLASH_HARDEST),
                                  .half_m = splash->half_m });
    }
    return true;
}

void sim_splash_hiss(Sim *sim, Vec3 at) {
    add_mark(sim, (SwimMark){ .kind = SWIM_HISS, .at = at, .hard = 1 });
}

void sim_splash_stones(Sim *sim) {
    for (int32_t i = 0; i < sim->bodies.impact_count; i++) {
        const GroundImpact *hit = &sim->bodies.impacts[i];
        const float mps = hit->normal_speed_mps;
        if (mps > 0) {
            (void)sim_splash(sim, &(Splash){ .at = hit->pos,
                                             .kg = 2 * hit->energy_j / (mps * mps),
                                             .mps = mps });
        }
    }
}
