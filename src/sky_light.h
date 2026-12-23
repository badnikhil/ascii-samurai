/* sky_light: the light that reaches the ground under a clear sky, in lux and with its colour,
 * from the places of the sun and the moon. The one record that shading, plants, animals and
 * villagers read; it is worked out afresh every step and carries nothing over, so sim_hash
 * covers it through the clock. No shadows, no clouds, one value for the whole world.
 * Within 30 % of the standard table of daylight at every sun altitude. */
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
    float limiting_magnitude;        /* faintest star the sky's brightness leaves visible */
} SkyLight;

SkyLight sky_light_at(const SimClock *clock); /* at SITE_LATITUDE_RAD */
/* the same for any place of the two; phase as moon_phase_angle_rad gives it */
SkyLight sky_light_from(Vec3 sun_dir, Vec3 moon_dir, float moon_phase_rad);

float sky_light_ground_lux(const SkyLight *light); /* all of it, on level ground */
/* Lux times colour on a surface of no particular direction: half level ground, half an upright
 * face turned to the light. Stands for the whole picture until each cell has its own light. */
Rgbf sky_light_mean(const SkyLight *light);
#endif
