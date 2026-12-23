#include "sky_dome.h"

#include <stdint.h>

#include "celestial.h"

/* The sky against the sun's altitude, tuned by eye on stills. Linear colours; the light of the
 * whole is about 1, whatever the hour: how bright 1 is, is the eye's to say (eye.h). */
typedef struct {
    float altitude_deg;
    Rgbf zenith, horizon, glow, halo; /* halo: of the sun */
    float belt, shadow;
} DomeRow;
static const DomeRow ROWS[] = {
    { -18, { .62f, .74f, 1.0f }, { 1.0f, 1.15f, 1.4f }, { 0, 0, 0 }, { 0, 0, 0 }, 0, 0 },
    { -14, { .45f, .62f, 1.1f }, { .80f, 1.1f, 1.7f }, { 1.4f, .85f, .6f }, { 0, 0, 0 }, 0, 0 },
    { -10, { .28f, .50f, 1.5f }, { .55f, 1.0f, 2.3f }, { 6, 2.4f, .9f }, { 0, 0, 0 }, 0, .15f },
    { -6, { .20f, .45f, 1.7f }, { .7f, 1.0f, 2.4f }, { 14, 4.2f, .7f }, { 2, .4f, 0 }, .5f, .45f },
    { -3, { .22f, .48f, 1.7f }, { 1.2f, 1.2f, 2.2f }, { 18, 5.2f, .6f }, { 9, 2, 0 }, 2.2f, .6f },
    { 0, { .26f, .60f, 1.8f }, { 1.8f, 1.5f, 1.9f }, { 17, 5.6f, .7f }, { 22, 7, .6f }, 2.4f, .5f },
    { 4, { .26f, .72f, 2.2f }, { 2.4f, 2.3f, 2.2f }, { 9, 4.5f, .9f }, { 16, 9, 2 }, .7f, 0 },
    { 12, { .24f, .78f, 2.5f }, { 3.2f, 4.0f, 4.6f }, { 2.4f, 1.6f, .4f }, { 9, 8, 5 }, 0, 0 },
    { 30, { .22f, .78f, 2.6f }, { 3.0f, 4.6f, 6.0f }, { 0, 0, 0 }, { 6, 7, 6.5f }, 0, 0 },
    { 90, { .22f, .78f, 2.6f }, { 3.0f, 4.6f, 6.0f }, { 0, 0, 0 }, { 6, 7, 6.5f }, 0, 0 },
};
enum { ROW_COUNT = sizeof ROWS / sizeof ROWS[0] };
static const Rgbf BELT_ROSE = { 1.0f, .30f, .45f };

/* The shadow's edge climbs a little faster than the sun sinks, for the air has a height. */
#define SHADOW_CLIMB 1.3f
/* The moon's halo comes up with its light: half of it at a fifth of a full moon, on a dark night.
 */
#define MOON_HALO 4.5f
#define MOON_HALO_HALF_LUX 0.05f

/* The covered sky is three times as bright overhead as at the horizon (the overcast sky of the CIE)
 * and as bright on the whole as the clear one. */
#define COVERED_ZENITH 1.5f
#define COVERED_HORIZON 0.5f

static void cover_with_clouds(SkyDome *sky, const SkyLight *light);
static Rgbf blend(Rgbf a, Rgbf b, float t);

SkyDome sky_dome_of(const SkyLight *light, Vec3 sun, Vec3 moon) {
    const float altitude_deg =
        celestial_altitude_rad(light->sun_dir) * (float)(1 / CELESTIAL_RAD_PER_DEG);
    int32_t upper = 1;
    while (upper < ROW_COUNT - 1 && altitude_deg > ROWS[upper].altitude_deg) {
        upper++;
    }
    const DomeRow *a = &ROWS[upper - 1], *b = &ROWS[upper];
    const float t =
        clampf((altitude_deg - a->altitude_deg) / (b->altitude_deg - a->altitude_deg), 0, 1);
    const float other_lux = MOON_HALO_HALF_LUX + light->sky_lux + light->sun_lux;
    SkyDome sky = {
        .zenith = blend(a->zenith, b->zenith, t),
        .horizon = blend(a->horizon, b->horizon, t),
        .glow = blend(a->glow, b->glow, t),
        .belt = rgbf_scaled(BELT_ROSE, lerpf(a->belt, b->belt, t)),
        .shadow = lerpf(a->shadow, b->shadow, t),
        .shadow_up = -light->sun_dir.z * SHADOW_CLIMB,
        .sun_halo = blend(a->halo, b->halo, t),
        .moon_halo = rgbf_scaled(light->moon_rgb,
                                 MOON_HALO * light->moon_lux / (light->moon_lux + other_lux)),
        .sun = sun,
        .moon = moon,
        .sun_side = vec2_norm((Vec2){ sun.x, sun.y }),
    };
    cover_with_clouds(&sky, light);
    return sky;
}

/* a grey veil over all of it, of the colour of the light that comes through */
static void cover_with_clouds(SkyDome *sky, const SkyLight *light) {
    const float open = sky_light_open_part(light);
    const float bright = 0.5f * rgbf_luminance(rgbf_add(sky->zenith, sky->horizon));
    const Rgbf grey = rgbf_scaled(light->sky_rgb, bright);
    sky->zenith = blend(rgbf_scaled(grey, COVERED_ZENITH), sky->zenith, open);
    sky->horizon = blend(rgbf_scaled(grey, COVERED_HORIZON), sky->horizon, open);
    sky->glow = rgbf_scaled(sky->glow, open);
    sky->belt = rgbf_scaled(sky->belt, open);
    sky->shadow *= open;
    sky->sun_halo = rgbf_scaled(sky->sun_halo, open);
    sky->moon_halo = rgbf_scaled(sky->moon_halo, open);
}

static Rgbf blend(Rgbf a, Rgbf b, float t) {
    return rgbf_add(rgbf_scaled(a, 1 - t), rgbf_scaled(b, t));
}
