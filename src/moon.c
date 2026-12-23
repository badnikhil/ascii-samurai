#include "moon.h"

#include <math.h>

#define PI 3.14159265358979323846
#define TWO_PI (2.0 * PI)
#define RAD_PER_DEG (PI / 180.0)
#define DEG_PER_RAD (180.0 / PI)

/* The calendar the sim clock counts. */
#define DAY_S 86400.0
#define YEAR_DAYS 365.0
#define FIRST_YEAR 1

/* The sun, as far as the moon needs it: its place on the ecliptic and the clock running on
 * local solar time (the sun is due south at 12:00, no equation of time).
 * ponytail: a mean sun on a circular orbit, up to 2.4 deg of longitude from the true sun; ask
 * the sun module for its ecliptic longitude in sun_longitude_rad once both are in the tree. */
#define OBLIQUITY_RAD (23.44 * RAD_PER_DEG) /* tilt of the Earth's axis (NASA Earth fact sheet) */
#define SUMMER_SOLSTICE_DAY 171.5           /* longitude 90 deg at noon on day 172 of year 1 */
#define SOLAR_NOON_DAY_FRACTION 0.5

/* The moon's orbit. Draconic month: Chapront-Touze and Chapront (1988) at J2000, like the
 * synodic month in the header; inclination: NASA Moon fact sheet. */
#define NEW_MOON_DAY 171.0 /* calendar day of a new moon on the node: 00:00, day 172, year 1 */
#define DRACONIC_MONTH_DAYS 27.212221               /* node to node */
#define ORBIT_INCLINATION_RAD (5.145 * RAD_PER_DEG) /* to the ecliptic */

/* Moonlight. Krisciunas and Schaefer (1991), eq. 8 and 9: above the atmosphere the moon gives
 * 10^(-0.4 (3.84 + 0.026 |a| + 4e-9 a^4)) footcandles at phase angle a degrees. The fit runs
 * straight through full moon, so the opposition surge (up to 35 % within 7 degrees of full) is
 * left out. */
#define FULL_MOON_SPACE_LUX 0.3133f /* 10^(-0.4 * 3.84) footcandles * 10.764 lux */
#define PHASE_DIMMING_MAG_PER_DEG 0.026f
#define PHASE_DIMMING_MAG_PER_DEG4 4.0e-9f
#define FLUX_LOG10_PER_MAG -0.4f
/* Clear-sky loss of direct light per air mass (IES daylight availability, 1984) and the relative
 * air mass of Kasten and Young (1989): 1 at the zenith, 38 at the horizon. */
#define CLEAR_SKY_EXTINCTION_PER_AIR_MASS 0.21f
#define AIR_MASS_HORIZON_TERM 0.50572f
#define AIR_MASS_ALTITUDE_OFFSET_DEG 6.07995f
#define AIR_MASS_EXPONENT -1.6364f

/* Rise and set search: the moon stays up or down for hours, so a coarse scan cannot step over a
 * pair of crossings; a lunar day is 1.035 days, so the scan always holds one of each. */
#define HORIZON_SCAN_STEP_DAYS (10.0 / 1440.0)
#define HORIZON_SCAN_STEPS 160
#define HORIZON_BISECTIONS 24 /* 10 minutes / 2^24: far below a millisecond */

typedef struct {
    double x, y, z;
} Dir; /* unit vector; the axes are named where one is made */

static Dir moon_horizon_dir(double calendar_day, double latitude_rad);
static double sun_longitude_rad(double calendar_day);
static double elongation_in_longitude_rad(double calendar_day);
static double ecliptic_latitude_rad(double calendar_day);
static Dir equatorial_of_ecliptic(double longitude_rad, double latitude_rad);
static double sidereal_angle_rad(double calendar_day);
static Dir horizon_of_equatorial(Dir star, double sidereal_rad, double latitude_rad);
static float phase_dimming(float phase_angle_rad);
static float clear_sky_transmission(float altitude_rad);
static double next_upward_crossing(double from_day, double latitude_rad, double up_sign);
static double crossing_in_scan_step(double below_day, double latitude_rad, double up_sign);
static double signed_height(double calendar_day, double latitude_rad, double up_sign);

double moon_calendar_day(int32_t year, int32_t day_of_year, double day_s) {
    return (year - FIRST_YEAR) * YEAR_DAYS + (day_of_year - 1) + day_s / DAY_S;
}

Vec3 moon_direction(double calendar_day, double latitude_rad) {
    const Dir moon = moon_horizon_dir(calendar_day, latitude_rad);
    return (Vec3){ (float)moon.x, (float)moon.y, (float)moon.z };
}

/* The sun is 389 times farther than the moon, so the phase angle is pi minus the angle between
 * them on the sky to within 0.15 degrees. */
float moon_phase_angle_rad(double calendar_day) {
    const double ahead = elongation_in_longitude_rad(calendar_day);
    const double elongation = acos(cos(ecliptic_latitude_rad(calendar_day)) * cos(ahead));
    return (float)copysign(PI - elongation, sin(ahead));
}

float moon_illuminated_fraction(float phase_angle_rad) {
    return 0.5f * (1.0f + cosf(phase_angle_rad));
}

/* The sun's direction is split along "up" and "left" across the moon's disc; both parts carry the
 * same factor cos(moon altitude), which the arctangent drops. */
float moon_bright_limb_angle_rad(Vec3 moon, Vec3 sun) {
    const float sun_along_moon = sun.x * moon.x + sun.y * moon.y + sun.z * moon.z;
    const float sun_up = sun.z - moon.z * sun_along_moon;
    const float sun_left = sun.y * moon.x - sun.x * moon.y;
    return atan2f(sun_left, sun_up);
}

float moon_illuminance_lux(float phase_angle_rad, float altitude_rad) {
    if (altitude_rad <= 0.0f) {
        return 0.0f;
    }
    return FULL_MOON_SPACE_LUX * phase_dimming(phase_angle_rad) *
           clear_sky_transmission(altitude_rad);
}

double moon_next_rise_day(double calendar_day, double latitude_rad) {
    return next_upward_crossing(calendar_day, latitude_rad, 1.0);
}

double moon_next_set_day(double calendar_day, double latitude_rad) {
    return next_upward_crossing(calendar_day, latitude_rad, -1.0);
}

static Dir moon_horizon_dir(double calendar_day, double latitude_rad) {
    const double longitude =
        sun_longitude_rad(calendar_day) + elongation_in_longitude_rad(calendar_day);
    const Dir moon = equatorial_of_ecliptic(longitude, ecliptic_latitude_rad(calendar_day));
    return horizon_of_equatorial(moon, sidereal_angle_rad(calendar_day), latitude_rad);
}

static double sun_longitude_rad(double calendar_day) {
    return 0.5 * PI + TWO_PI * (calendar_day - SUMMER_SOLSTICE_DAY) / YEAR_DAYS;
}

/* How far the moon has run ahead of the sun along the ecliptic: 0 new, pi full. */
static double elongation_in_longitude_rad(double calendar_day) {
    return TWO_PI * (calendar_day - NEW_MOON_DAY) / MOON_SYNODIC_MONTH_DAYS;
}

static double ecliptic_latitude_rad(double calendar_day) {
    const double from_node_rad = TWO_PI * (calendar_day - NEW_MOON_DAY) / DRACONIC_MONTH_DAYS;
    return ORBIT_INCLINATION_RAD * sin(from_node_rad);
}

/* Equatorial axes: x to the spring equinox, y 90 degrees east of it on the equator, z to the
 * north celestial pole. */
static Dir equatorial_of_ecliptic(double longitude_rad, double latitude_rad) {
    const double along_solstice = cos(latitude_rad) * sin(longitude_rad);
    const double off_ecliptic = sin(latitude_rad);
    return (Dir){ cos(latitude_rad) * cos(longitude_rad),
                  cos(OBLIQUITY_RAD) * along_solstice - sin(OBLIQUITY_RAD) * off_ecliptic,
                  sin(OBLIQUITY_RAD) * along_solstice + cos(OBLIQUITY_RAD) * off_ecliptic };
}

/* The right ascension now on the meridian: the sun's, plus the turn since solar noon. */
static double sidereal_angle_rad(double calendar_day) {
    const double sun_longitude = sun_longitude_rad(calendar_day);
    const double sun_right_ascension =
        atan2(cos(OBLIQUITY_RAD) * sin(sun_longitude), cos(sun_longitude));
    return sun_right_ascension + TWO_PI * (calendar_day - SOLAR_NOON_DAY_FRACTION);
}

/* Horizon axes: x east, y north, z up. */
static Dir horizon_of_equatorial(Dir star, double sidereal_rad, double latitude_rad) {
    const double to_meridian = star.x * cos(sidereal_rad) + star.y * sin(sidereal_rad);
    const double to_west = star.x * sin(sidereal_rad) - star.y * cos(sidereal_rad);
    return (Dir){ -to_west, cos(latitude_rad) * star.z - sin(latitude_rad) * to_meridian,
                  sin(latitude_rad) * star.z + cos(latitude_rad) * to_meridian };
}

static float phase_dimming(float phase_angle_rad) {
    const float phase_deg = fabsf(phase_angle_rad) * (float)DEG_PER_RAD;
    const float phase_deg2 = phase_deg * phase_deg;
    const float dimming_mag = PHASE_DIMMING_MAG_PER_DEG * phase_deg +
                              PHASE_DIMMING_MAG_PER_DEG4 * phase_deg2 * phase_deg2;
    return powf(10.0f, FLUX_LOG10_PER_MAG * dimming_mag);
}

static float clear_sky_transmission(float altitude_rad) {
    const float altitude_deg = altitude_rad * (float)DEG_PER_RAD;
    const float horizon_term = AIR_MASS_HORIZON_TERM *
                               powf(altitude_deg + AIR_MASS_ALTITUDE_OFFSET_DEG, AIR_MASS_EXPONENT);
    const float air_mass = 1.0f / (sinf(altitude_rad) + horizon_term);
    return expf(-CLEAR_SKY_EXTINCTION_PER_AIR_MASS * air_mass);
}

/* Rises and sets are both upward crossings: of the moon's height for a rise (up_sign +1), of
 * its depth below the horizon for a set (up_sign -1). */
static double next_upward_crossing(double from_day, double latitude_rad, double up_sign) {
    for (int32_t step = 0; step < HORIZON_SCAN_STEPS; step++) {
        const double below_day = from_day + step * HORIZON_SCAN_STEP_DAYS;
        const double above_day = below_day + HORIZON_SCAN_STEP_DAYS;
        if (signed_height(below_day, latitude_rad, up_sign) < 0.0 &&
            signed_height(above_day, latitude_rad, up_sign) >= 0.0) {
            return crossing_in_scan_step(below_day, latitude_rad, up_sign);
        }
    }
    return NAN;
}

static double crossing_in_scan_step(double below_day, double latitude_rad, double up_sign) {
    double above_day = below_day + HORIZON_SCAN_STEP_DAYS;
    for (int32_t halving = 0; halving < HORIZON_BISECTIONS; halving++) {
        const double middle_day = 0.5 * (below_day + above_day);
        if (signed_height(middle_day, latitude_rad, up_sign) < 0.0) {
            below_day = middle_day;
        } else {
            above_day = middle_day;
        }
    }
    return above_day;
}

static double signed_height(double calendar_day, double latitude_rad, double up_sign) {
    return up_sign * moon_horizon_dir(calendar_day, latitude_rad).z;
}
