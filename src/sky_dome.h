/* sky_dome: the colour of the sky in every direction. Clear: deep above, pale at the horizon, warm
 * round a low sun; after sunset a glow where it went down and, opposite, the shadow of the earth
 * climbing with a rosy belt over it. The more of it clouds cover, the more it is an even grey;
 * clouds have no shapes here. What the sky looks like; how much light it gives is
 * sky_light's to say. */
#ifndef SKY_DOME_H
#define SKY_DOME_H
#include "rgbf.h"
#include "sky_light.h"
#include "vec.h"

typedef struct { /* one moment's sky; 1 is the brightness of an average sky at that moment */
    Rgbf zenith, horizon;
    Rgbf glow;       /* added low down on the sun's side */
    Rgbf belt;       /* added over the earth's shadow */
    float shadow;    /* 0..1, the part of the light that is missing in the shadow */
    float shadow_up; /* sine of the height of its edge, straight opposite the sun */
    Rgbf sun_halo, moon_halo;
    Vec3 sun, moon; /* unit, toward them */
    Vec2 sun_side;  /* unit, the same on the ground */
} SkyDome;

/* sine of the height at which a quarter of each is left */
#define SKY_DOME_PALE_UP 0.35f
#define SKY_DOME_GLOW_UP 0.28f
#define SKY_DOME_SHADOW_BLUR 0.05f /* half the width of the shadow's edge, and of the belt */
#define SKY_DOME_HALO_RAD 0.11f    /* from the middle of the sun or moon to half its halo */

/* sun, moon: unit vectors toward where they are shown: light->sun_dir and moon_dir, unless a
 * picture puts them elsewhere */
SkyDome sky_dome_of(const SkyLight *light, Vec3 sun, Vec3 moon);

/* 1 at 0, 1/2 at 1, then ever slower towards 0: the shape of every glow here */
static inline float sky_dome_falloff(float square) {
    return 1 / (1 + square);
}

/* toward: unit, not below the horizon. PERF: no branch and no call, so four are done at once: 61 us
 * for the whole sky and both discs against 105 (make bench, 2026-12-23). */
static inline Rgbf sky_dome_light(const SkyDome *sky, Vec3 toward) {
    const float up = toward.z;
    const float beside = toward.x * sky->sun_side.x + toward.y * sky->sun_side.y;
    const float sunward = 0.5f + 0.5f * beside, away = 1 - sunward; /* 1/2 overhead */

    const float half_pale = sky_dome_falloff(up / SKY_DOME_PALE_UP), pale = half_pale * half_pale;
    const float glow_up = up / SKY_DOME_GLOW_UP, half_glow = sky_dome_falloff(glow_up * glow_up);
    const float glow = sunward * sunward * half_glow * half_glow;

    const float edge = sky->shadow_up * (away * away * 2 - 1);
    const float over = (up - edge) / SKY_DOME_SHADOW_BLUR;
    const float in_shadow = 0.5f - 0.5f * over / (1 + fabsf(over));
    const float dark = 1 - sky->shadow * in_shadow * away;
    const float belt = away * away * sky_dome_falloff((over - 1.5f) * (over - 1.5f) * 0.25f);

    const float halo = 2 / (SKY_DOME_HALO_RAD * SKY_DOME_HALO_RAD);
    const float sun = sky_dome_falloff((1 - vec3_dot(toward, sky->sun)) * halo);
    const float moon = sky_dome_falloff((1 - vec3_dot(toward, sky->moon)) * halo);
    const float zenith = (1 - pale) * dark, horizon = pale * dark;
#define SKY_DOME_CHANNEL(c)                                                                        \
    (zenith * sky->zenith.c + horizon * sky->horizon.c + glow * sky->glow.c + belt * sky->belt.c + \
     sun * sky->sun_halo.c + moon * moon * sky->moon_halo.c)
    return (Rgbf){ SKY_DOME_CHANNEL(r), SKY_DOME_CHANNEL(g), SKY_DOME_CHANNEL(b) };
#undef SKY_DOME_CHANNEL
}
#endif
