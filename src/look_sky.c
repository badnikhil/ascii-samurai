#include "look_sky.h"

#include <math.h>

#include "celestial.h"
#include "moon.h"
#include "sim.h"

/* Real skies span a hundred million to one. Here a level against the sine of the sun's height, by
 * eye: under 0.55 by day, for what is brighter glares (glow.glsl), and at night nearly black. */
typedef struct {
    float sun_z, level;
} LevelRow;
static const LevelRow LEVELS[] = { { -0.309f, 0.0f },  { -0.208f, 0.007f }, { -0.105f, 0.042f },
                                   { -0.052f, 0.085f }, { 0.0f, 0.150f },    { 0.087f, 0.200f },
                                   { 0.34f, 0.230f },   { 1.0f, 0.240f } };
enum { LEVEL_COUNT = sizeof LEVELS / sizeof LEVELS[0] };
#define FULL_MOON_LUX 0.25f
#define FULL_MOON_LEVEL 0.030f
#define DULL 0.35f /* so much darker is the air behind a closed cover */

LookSky look_sky_at(const Sim *sim, float back_s) {
    const SimClock *clock = sim_clock(sim);
    const SkyLight *light = sim_sky(sim);
    const float dull = 1 - DULL * light->cloud_cover * light->cloud_cover * light->cloud_cover;
    const double back_rad =
        (double)(back_s * clock->time_scale) * (CELESTIAL_TAU / CLOCK_DAY_S);
    const StarTime time = star_time_at(clock, light);
    const float moon_lux = moon_illuminance_lux(light->moon_phase_rad,
                                                celestial_altitude_rad(light->moon_dir));
    const float lit = moon_illuminated_fraction(light->moon_phase_rad);
    return (LookSky){
        .clouds = look_clouds_at(&sim->wind, light->cloud_cover, sim_seed(sim), back_s),
        .to_moon = light->moon_dir,
        .by_sun = dull * look_sky_level(light->sun_dir.z),
        .by_moon = FULL_MOON_LEVEL * sqrtf(clampf(moon_lux / FULL_MOON_LUX, 0, 1)),
        .moon_seen = clampf((lit - 0.0115f) / 0.0085f, 0, 1), /* as in the side view */
        .stars = &sim->stars,
        .turn = stars_turn_at(time.sidereal_angle_rad - back_rad),
        .faintest = stars_limiting_magnitude(light->sky_lux), /* clouds hide them one by one */
        .meteor = stars_meteor_at(&sim->stars, time.real_s - (double)back_s),
    };
}

float look_sky_level(float sun_z) {
    if (sun_z <= LEVELS[0].sun_z) {
        return LEVELS[0].level;
    }
    int32_t i = 1;
    while (i < LEVEL_COUNT - 1 && LEVELS[i].sun_z < sun_z) {
        i++;
    }
    const LevelRow *low = &LEVELS[i - 1], *high = &LEVELS[i];
    return lerpf(low->level, high->level,
                 clampf((sun_z - low->sun_z) / (high->sun_z - low->sun_z), 0, 1));
}
