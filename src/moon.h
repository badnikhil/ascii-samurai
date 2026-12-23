/* moon: where the moon is in the sky, how much of its disc is lit and how much
 * light it gives, for any calendar instant. Pure functions of time and site
 * latitude: no state, no clock. The moon runs round the ecliptic at a constant
 * rate ahead of the sun (the sun module's) and swings 5.1 degrees either side of
 * it. Against the real moon it rises, culminates and sets typically 20 and at
 * worst about 50 minutes off, and rises typically 1.5 and at worst 4.5 degrees
 * off along the horizon. Left out: the eccentricity of its orbit (6.3 degrees in
 * longitude, 11 % in brightness) and the sun's pull on it, parallax (up to
 * 1 degree in altitude), refraction, eclipses. */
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

/* Sun-moon-observer angle in (-pi, pi], positive while waxing and negative while
 * waning. Its size is pi at a new moon and 0 at a full moon that stand on the
 * ecliptic, and up to 5.1 degrees away from that otherwise; so at new and full
 * moon the sign flips with a jump of up to 10.3 degrees. */
float moon_phase_angle_rad(double calendar_day);

/* Lit part of the disc, 0 (new) .. 1 (full). */
float moon_illuminated_fraction(float phase_angle_rad);

/* Moonlight on a surface facing the moon, at the ground under a clear sky, in
 * lux; on level ground multiply by sin(altitude). 0 when the moon is down. */
float moon_illuminance_lux(float phase_angle_rad, float altitude_rad);

/* The first instant after calendar_day, as a calendar day, at which the moon's
 * centre crosses the horizon going up (rise), stands highest, due south or
 * north on the meridian (culmination), or crosses the horizon going down
 * (set). Within 61 degrees of the equator each comes round in under 26 hours.
 * Nearer the poles the moon can stay up or down for days: rise and set are NAN
 * when there is none in the 26.7 hours searched. */
double moon_next_rise_day(double calendar_day, double latitude_rad);
double moon_next_culmination_day(double calendar_day, double latitude_rad);
double moon_next_set_day(double calendar_day, double latitude_rad);
#endif
