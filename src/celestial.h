/* celestial: the geometry of the sky that the sun, the moon and the stars share.
 * A point of the celestial sphere is named by its declination (angle north of
 * the celestial equator) and its hour angle (how far the sky has turned since
 * the point crossed the meridian: 0 at its highest, positive afterwards, one
 * turn per day). For an observer at a latitude these functions turn that pair
 * into a world direction (x east, y north, z up). Double inside, float out. */
#ifndef CELESTIAL_H
#define CELESTIAL_H
#include <math.h>

#include "vec.h"

#define CELESTIAL_TAU 6.283185307179586 /* radians in one turn */
#define CELESTIAL_RAD_PER_DEG (CELESTIAL_TAU / 360.0)
/* tilt of the Earth's axis against its orbit: 23.439 deg at J2000, falling 0.00015 deg a year */
#define CELESTIAL_OBLIQUITY_RAD (23.44 * CELESTIAL_RAD_PER_DEG)
#define CELESTIAL_NOON_DAY_FRACTION 0.5
/* where the world is: 35.0 N, the Kyoto basin (the city is at 35.01 N) */
#define SITE_LATITUDE_RAD (35.0 * CELESTIAL_RAD_PER_DEG)

/* Unit vector toward the point of the sky with this declination and hour angle. */
static inline Vec3 celestial_direction(double declination_rad, double hour_angle_rad,
                                       double latitude_rad) {
    double sin_declination = sin(declination_rad);
    double cos_declination = cos(declination_rad);
    double sin_latitude = sin(latitude_rad);
    double cos_latitude = cos(latitude_rad);
    double cos_hour_angle = cos(hour_angle_rad);
    double east = -cos_declination * sin(hour_angle_rad);
    double north = cos_latitude * sin_declination - sin_latitude * cos_declination * cos_hour_angle;
    double up = sin_latitude * sin_declination + cos_latitude * cos_declination * cos_hour_angle;
    return (Vec3){ (float)east, (float)north, (float)up };
}

/* The right ascension now on the meridian: the sun's, plus its turn since solar noon (the clock is
 * local solar time: the sun is due south at 12:00). A star's hour angle is this minus its own right
 * ascension. calendar_day as clock_calendar_day gives it. */
static inline double celestial_sidereal_angle_rad(double calendar_day, double sun_longitude_rad) {
    const double sun_right_ascension =
        atan2(cos(CELESTIAL_OBLIQUITY_RAD) * sin(sun_longitude_rad), cos(sun_longitude_rad));
    return sun_right_ascension + CELESTIAL_TAU * (calendar_day - CELESTIAL_NOON_DAY_FRACTION);
}

/* Angle of a unit direction above the horizon, [-pi/2, pi/2]. */
static inline float celestial_altitude_rad(Vec3 direction) {
    return asinf(clampf(direction.z, -1.0f, 1.0f));
}

/* Clear-sky loss of direct light per air mass, natural logarithm (IES daylight availability, 1984);
 * for the sun and the moon. */
#define CLEAR_SKY_EXTINCTION_PER_AIR_MASS 0.21f

/* How much more air a ray from this altitude comes through than one from the zenith: 1 there, 38 at
 * the horizon (Kasten and Young, 1989). Not for altitudes more than 1 degree below it. */
static inline float celestial_air_mass(float altitude_deg) {
    const float horizon_term = 0.50572f * powf(altitude_deg + 6.07995f, -1.6364f);
    return 1 / (sinf(altitude_deg * (float)CELESTIAL_RAD_PER_DEG) + horizon_term);
}

/* Compass bearing of a direction: from north through east, [0, 2 pi). The world heading
 * (0 = east, counter-clockwise) is pi/2 minus this. */
static inline float celestial_azimuth_rad(Vec3 direction) {
    float azimuth = atan2f(direction.x, direction.y);
    return azimuth < 0.0f ? azimuth + (float)CELESTIAL_TAU : azimuth;
}

/* Shadow of the top of a vertical post on level ground, as a vector from its foot (x east,
 * y north, metres), for a light in `direction`. Only meaningful while direction.z > 0. */
static inline Vec2 celestial_shadow_m(Vec3 direction, float height_m) {
    float reach = -height_m / direction.z;
    return (Vec2){ direction.x * reach, direction.y * reach };
}
#endif
