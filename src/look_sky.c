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
#define STORM_DULL 0.35f /* and that much more when it pours: */
#define POURS_MM_H 10.0f
/* From broken clouds to one layer. An overcast hour has 0.92 (climate.c). */
#define CLOSES_AT 0.76f
#define CLOSED_AT 0.90f
#define SURELY_FALLS_MM_H 2.0f
/* The sky goes on by itself, so that every day has another one: this far a day, metres. Slow
 * against the wind: 2 m/s and 0.3 m/s of play. */
#define DECK_ROUND_M 262144.0
static const double DECK_A_DAY_M[2] = { 2310, 1730 }, CLOUDS_A_DAY_M[2] = { 331, 197 };

static LookClouds of_this_day(LookClouds clouds, double day);
static float gone_round(double at_m, double round_m);

LookSky look_sky_at(const Sim *sim, float back_s) {
    const SimClock *clock = sim_clock(sim);
    const SkyLight *light = sim_sky(sim);
    const float cover = sim_atmosphere(sim)->cloud_cover; /* of the whole sky, not over her */
    const float dull = 1 - DULL * light->cloud_cover * light->cloud_cover * light->cloud_cover;
    const double back_rad =
        (double)(back_s * clock->time_scale) * (CELESTIAL_TAU / CLOCK_DAY_S);
    const double day = clock_calendar_day(clock);
    const float falls_mm_h = sim_atmosphere(sim)->rain_rate_mm_h;
    const StarTime time = star_time_at(clock, light);
    const float moon_lux = moon_illuminance_lux(light->moon_phase_rad,
                                                celestial_altitude_rad(light->moon_dir));
    const float lit = moon_illuminated_fraction(light->moon_phase_rad);
    return (LookSky){
        .clouds = of_this_day(
            look_clouds_at(&sim->wind, cover, sim_seed(sim), back_s), day),
        .closed = look_sky_closed(cover, falls_mm_h),
        .deck_m = { gone_round(DECK_A_DAY_M[0] * day - 2 * sim->wind.drift_x_m, DECK_ROUND_M),
                    gone_round(DECK_A_DAY_M[1] * day - 2 * sim->wind.drift_y_m, DECK_ROUND_M) },
        .to_moon = light->moon_dir,
        .by_sun = dull * (1 - STORM_DULL * fminf(falls_mm_h / POURS_MM_H, 1)) * look_sky_level(light->sun_dir.z),
        .by_moon = FULL_MOON_LEVEL * sqrtf(clampf(moon_lux / FULL_MOON_LUX, 0, 1)),
        .moon_seen = clampf((lit - 0.0115f) / 0.0085f, 0, 1), /* as in the side view */
        .stars = &sim->stars,
        .turn = stars_turn_at(time.sidereal_angle_rad - back_rad),
        .faintest = stars_limiting_magnitude(light->sky_lux), /* clouds hide them one by one */
        .meteor = stars_meteor_at(&sim->stars, time.real_s - (double)back_s),
    };
}

static LookClouds of_this_day(LookClouds clouds, double day) {
    clouds.corner_m.x = gone_round((double)clouds.corner_m.x + CLOUDS_A_DAY_M[0] * day,
                                   (double)CLOUD_ROUND_M);
    clouds.corner_m.y = gone_round((double)clouds.corner_m.y + CLOUDS_A_DAY_M[1] * day,
                                   (double)CLOUD_ROUND_M);
    clouds.sky_m.x = gone_round((double)clouds.sky_m.x + CLOUDS_A_DAY_M[0] * day,
                                (double)CLOUD_SKY_ROUND_M);
    clouds.sky_m.y = gone_round((double)clouds.sky_m.y + CLOUDS_A_DAY_M[1] * day,
                                (double)CLOUD_SKY_ROUND_M);
    return clouds;
}

static float gone_round(double at_m, double round_m) {
    const double rest_m = fmod(at_m, round_m);
    return (float)(rest_m < 0 ? rest_m + round_m : rest_m);
}

float look_sky_closed(float cloud_cover, float falls_mm_h) {
    const float cover = clampf((cloud_cover - CLOSES_AT) / (CLOSED_AT - CLOSES_AT), 0, 1);
    return fmaxf(cover * cover * (3 - 2 * cover), fminf(falls_mm_h / SURELY_FALLS_MM_H, 1));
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
