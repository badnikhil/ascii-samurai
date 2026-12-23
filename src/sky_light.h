/* sky_light: the light that reaches the ground, in lux and with its colour, from the places of the
 * sun and the moon and the part of the sky that clouds cover. The one record that shading, plants,
 * animals and villagers read; it is worked out afresh every step and carries nothing over, so
 * sim_hash covers it through the clock and the atmosphere. One value for the whole world; what a
 * shadow takes away is in sky_light_shade. A clear sky is within 30 % of the standard table of
 * daylight down to a sun 12 degrees below the horizon; deeper, the table fades to nothing and
 * starlight is added. */
#ifndef SKY_LIGHT_H
#define SKY_LIGHT_H
#include "clock.h"
#include "rgbf.h"
#include "vec.h"

typedef struct {
    Vec3 sun_dir, moon_dir;          /* unit, toward them; z < 0 below the horizon */
    float sun_lux, moon_lux;         /* on a surface that faces them; times dir.z on level ground */
    float sky_lux;                   /* on level ground, from the whole sky, stars included */
    Rgbf sun_rgb, sky_rgb, moon_rgb; /* luminance 1 */
    float moon_phase_rad;            /* as moon_phase_angle_rad gives it */
    float cloud_cover;               /* 0..1; its effect is in all of the above */
} SkyLight;

SkyLight sky_light_at(const SimClock *clock); /* of a clear sky at SITE_LATITUDE_RAD */
/* the same for any place of the two; phase as moon_phase_angle_rad gives it */
SkyLight sky_light_from(Vec3 sun_dir, Vec3 moon_dir, float moon_phase_rad);

/* What is left of a clear sky's light under clouds that cover this part of the sky, 0..1: dimmer,
 * from all of the sky instead of from the sun, and so without its blue. */
SkyLight sky_light_under_clouds(const SkyLight *clear, float cloud_cover);
/* the part, 0..1, of the time that the sun, the moon or a star is not behind a cloud */
static inline float sky_light_open_part(const SkyLight *light) {
    return 1 - light->cloud_cover * light->cloud_cover;
}
/* 0..1: how much is seen of the disc of the sun or the moon, or of a star. Clouds hide them sooner
 * than they take their light: what still comes through is spread out. By eye: nothing is left
 * from a cover of 0.9 on, or the full moon looks like a coin before the dark sky. */
#define SKY_LIGHT_DISC_LOST 0.2f
static inline float sky_light_disc_seen(const SkyLight *light) {
    const float open =
        (sky_light_open_part(light) - SKY_LIGHT_DISC_LOST) / (1 - SKY_LIGHT_DISC_LOST);
    return open > 0 ? open * open : 0;
}

/* The way of light down through a clear sky from this altitude: the part that arrives, 0..1, and
 * what is left of the colour of white light, luminance 1. */
float sky_light_through_air(float altitude_rad);
Rgbf sky_light_hue_from(float altitude_rad);
float sky_light_ground_lux(const SkyLight *light); /* all of it, on level ground */
/* Lux times colour on a surface of no particular direction: half level ground, half an upright
 * face turned to the light. Stands for the whole picture until each cell has its own light. */
Rgbf sky_light_mean(const SkyLight *light);

typedef struct {
    Vec3 to_light; /* unit, toward the one that casts the shadows: the stronger of sun and moon */
    Rgbf left;    /* the part of sky_light_mean that a place in its shadow still gets, per colour */
    float direct; /* the part of its luminance that comes straight from there */
} SkyShade;
SkyShade sky_light_shade(const SkyLight *light);
#endif
