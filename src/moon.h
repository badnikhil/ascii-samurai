/* moon: where the moon is in the sky, how much of its disc is lit and how much
 * light it gives, for any calendar instant. Pure functions of time and site
 * latitude: no state, no clock. A mean-motion ephemeris, good to a few degrees:
 * the moon runs round the ecliptic at a constant rate ahead of the sun (the
 * sun module's) and swings 5.1 degrees either side of it. Left out: the
 * eccentricity of its orbit (up to 6.3 degrees in longitude, 11 % in
 * brightness), parallax (up to 1 degree in altitude), refraction, eclipses. */
#ifndef MOON_H
#define MOON_H
#include <stdint.h>

#include "vec.h"

#define MOON_SYNODIC_MONTH_DAYS 29.530589 /* new moon to new moon */

/* Calendar time as one number: days since 00:00 on day 1 of year 1, in years of
 * 365 days. day_of_year counts from 1, day_s is seconds since local midnight.
 * The moon is new at 00:00 on day 172 of year 1. */
double moon_calendar_day(int32_t year, int32_t day_of_year, double day_s);

/* Unit vector from the site to the moon's centre: x east, y north, z up. z is
 * the sine of the altitude, negative when the moon is down. */
Vec3 moon_direction(double calendar_day, double latitude_rad);

/* Sun-moon-observer angle in (-pi, pi]: pi at new moon, 0 at full moon;
 * positive while waxing, negative while waning. */
float moon_phase_angle_rad(double calendar_day);

/* Lit part of the disc, 0 (new) .. 1 (full). */
float moon_illuminated_fraction(float phase_angle_rad);

/* Which way the lit edge faces for someone looking at the moon: the angle from
 * straight up to the sun's side of the disc, counter-clockwise positive, in
 * (-pi, pi]. 0 = lit side up, pi/2 = lit side to the left. moon and sun are the
 * unit vectors towards them in world axes; 0 when the sun is exactly in front
 * of or behind the moon. */
float moon_bright_limb_angle_rad(Vec3 moon, Vec3 sun);

/* Moonlight on a surface facing the moon, at the ground under a clear sky, in
 * lux; on level ground multiply by sin(altitude). 0 when the moon is down. */
float moon_illuminance_lux(float phase_angle_rad, float altitude_rad);

/* The first instant after calendar_day, as a calendar day, at which the moon's
 * centre crosses the horizon going up (rise), stands highest, due south or
 * north on the meridian (culmination), or crosses the horizon going down
 * (set). Rise and set are for latitudes within 61 degrees of the equator,
 * where the moon does both every day; NAN nearer the poles when it does not
 * within a day. */
double moon_next_rise_day(double calendar_day, double latitude_rad);
double moon_next_culmination_day(double calendar_day, double latitude_rad);
double moon_next_set_day(double calendar_day, double latitude_rad);
#endif
