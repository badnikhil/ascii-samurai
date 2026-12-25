/* nature_fixture: a small level world with a hero in it, for the tests of what is heard outdoors.
 */
#ifndef NATURE_FIXTURE_H
#define NATURE_FIXTURE_H
#include <math.h>

#include "ears.h"
#include "grass_fixture.h"
#include "sim.h"

#define OUTDOORS_SEED 7u
#define OUTDOORS_POSTS 129
#define OUTDOORS_MIDDLE_M 64.0f
#define SECONDS(s) ((int32_t)((s) * SIM_HZ))

typedef struct {
    Sim sim;   /* level ground at 0 m, short grass all over, no sea, no wind, dry; she stands in the
                  middle. It is not stepped: the tests set what they need. */
    Ears ears; /* the right of the screen is east */
} Outdoors;

static inline bool outdoors_setup(Outdoors *o) {
    Sim *sim = &o->sim;
    const SimConfig config = { .seed = OUTDOORS_SEED };
    if (!sim_init_with_terrain(sim, &config, OUTDOORS_POSTS, OUTDOORS_POSTS)) {
        return false;
    }
    sim_set_hero(sim, world_add_entity(&sim->world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M));
    sim_place_hero(sim, (Vec2){ OUTDOORS_MIDDLE_M, OUTDOORS_MIDDLE_M });
    plant_evenly(&sim->grass, 20, 20);
    sim->grass.is_sown = true;
    grass_fields_changed(&sim->grass);
    wind_set_mean(&sim->wind, (Vec2){ 0 });
    sim->atmosphere.rain_rate_mm_h = 0;
    sim->atmosphere.temp_c = 22;
    o->ears = (Ears){ { OUTDOORS_MIDDLE_M, OUTDOORS_MIDDLE_M, STATURE_M }, { 1, 0 } };
    return true;
}

static inline void outdoors_teardown(Outdoors *o) {
    sim_shutdown(&o->sim);
}

/* the day and the hour with the sun of that moment; the air stays as it is */
static inline void outdoors_at(Outdoors *o, int32_t day, float hour) {
    clock_set_calendar(&o->sim.clock, day, (double)hour * CLOCK_HOUR_S);
    o->sim.sky = sky_light_at(&o->sim.clock);
}

static inline float power_of(const SoundBed *bed) {
    return bed->pa.left * bed->pa.left + bed->pa.right * bed->pa.right;
}

/* how loud a strike begins at the two ears */
static inline float power_of_strike(const SoundStrike *strike) {
    const float pa = strike->tone_pa + strike->noise_pa;
    return pa * pa *
           (strike->gain.left * strike->gain.left + strike->gain.right * strike->gain.right);
}
#endif
