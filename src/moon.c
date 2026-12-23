#include "moon.h"

#include <math.h>

#include "celestial.h"
#include "sun.h"

#define HALF_TURN (CELESTIAL_TAU / 2.0)
#define DEG_PER_RAD (1.0 / CELESTIAL_RAD_PER_DEG)

/* The calendar the sim clock counts. */
#define DAY_S 86400.0
#define YEAR_DAYS 365.0
#define FIRST_YEAR 1
#define FIRST_DAY_OF_YEAR 1
/* The clock is local solar time: the sun is due south at 12:00. */
#define SOLAR_NOON_DAY_FRACTION 0.5

/* The moon's orbit. Draconic month: Chapront-Touze and Chapront (1988) at J2000, like the
 * synodic month in the header; inclination: NASA Moon fact sheet. */
#define NEW_MOON_DAY 171.0 /* calendar day of a new moon on the node: 00:00, day 172, year 1 */
#define DRACONIC_MONTH_DAYS 27.212221                         /* node to node */
#define ORBIT_INCLINATION_RAD (5.145 * CELESTIAL_RAD_PER_DEG) /* to the ecliptic */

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

/* Rise, culmination and set search: the moon stays up, down, east or west for hours, so a
 * coarse scan cannot step over a pair of crossings; a lunar day is 1.035 days, so the scan
 * always holds one of each. */
#define CROSSING_SCAN_STEP_DAYS (10.0 / 1440.0)
#define CROSSING_SCAN_STEPS 160
#define CROSSING_BISECTIONS 24 /* 10 minutes / 2^24: far below a millisecond */

typedef struct {
    double right_ascension_rad; /* east along the equator from the March equinox */
    double declination_rad;     /* north of the equator */
} Equatorial;

/* Something about the moon that climbs through zero at the instant searched for. */
typedef double (*Climb)(double calendar_day, double latitude_rad);

static double elongation_in_longitude_rad(double calendar_day);
static double ecliptic_latitude_rad(double calendar_day);
static Equatorial equatorial_of_ecliptic(double longitude_rad, double latitude_rad);
static double sidereal_angle_rad(double calendar_day, double sun_longitude_rad);
static float phase_dimming(float phase_angle_rad);
static float clear_sky_transmission(float altitude_rad);
static double next_climb_through_zero(double from_day, double latitude_rad, Climb climb);
static double zero_in_scan_step(double below_day, double latitude_rad, Climb climb);
static double height_above_horizon(double calendar_day, double latitude_rad);
static double depth_below_horizon(double calendar_day, double latitude_rad);
static double reach_west_of_meridian(double calendar_day, double latitude_rad);

double moon_calendar_day(int32_t year, int32_t day_of_year, double day_s) {
    return (year - FIRST_YEAR) * YEAR_DAYS + (day_of_year - FIRST_DAY_OF_YEAR) + day_s / DAY_S;
}

/* The sun's longitude is asked for the whole calendar time in seconds from the first day: the
 * sun module carries seconds beyond a day into days and years. */
Vec3 moon_direction(double calendar_day, double latitude_rad) {
    const double sun_longitude =
        sun_ecliptic_longitude_rad(FIRST_DAY_OF_YEAR, calendar_day * DAY_S);
    const double longitude = sun_longitude + elongation_in_longitude_rad(calendar_day);
    const Equatorial moon = equatorial_of_ecliptic(longitude, ecliptic_latitude_rad(calendar_day));
    const double hour_angle =
        sidereal_angle_rad(calendar_day, sun_longitude) - moon.right_ascension_rad;
    return celestial_direction(moon.declination_rad, hour_angle, latitude_rad);
}

/* The sun is 389 times farther than the moon, so the phase angle is pi minus the angle between
 * them on the sky to within 0.15 degrees. */
float moon_phase_angle_rad(double calendar_day) {
    const double ahead = elongation_in_longitude_rad(calendar_day);
    const double elongation = acos(cos(ecliptic_latitude_rad(calendar_day)) * cos(ahead));
    return (float)copysign(HALF_TURN - elongation, sin(ahead));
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
    return next_climb_through_zero(calendar_day, latitude_rad, height_above_horizon);
}

double moon_next_culmination_day(double calendar_day, double latitude_rad) {
    return next_climb_through_zero(calendar_day, latitude_rad, reach_west_of_meridian);
}

double moon_next_set_day(double calendar_day, double latitude_rad) {
    return next_climb_through_zero(calendar_day, latitude_rad, depth_below_horizon);
}

/* How far the moon has run ahead of the sun along the ecliptic: 0 new, pi full. */
static double elongation_in_longitude_rad(double calendar_day) {
    return CELESTIAL_TAU * (calendar_day - NEW_MOON_DAY) / MOON_SYNODIC_MONTH_DAYS;
}

static double ecliptic_latitude_rad(double calendar_day) {
    const double from_node_rad =
        CELESTIAL_TAU * (calendar_day - NEW_MOON_DAY) / DRACONIC_MONTH_DAYS;
    return ORBIT_INCLINATION_RAD * sin(from_node_rad);
}

static Equatorial equatorial_of_ecliptic(double longitude_rad, double latitude_rad) {
    const double sin_tilt = sin(CELESTIAL_OBLIQUITY_RAD);
    const double cos_tilt = cos(CELESTIAL_OBLIQUITY_RAD);
    const double to_equinox = cos(latitude_rad) * cos(longitude_rad);
    const double to_solstice = cos(latitude_rad) * sin(longitude_rad);
    const double off_ecliptic = sin(latitude_rad);
    return (Equatorial){ atan2(cos_tilt * to_solstice - sin_tilt * off_ecliptic, to_equinox),
                         asin(sin_tilt * to_solstice + cos_tilt * off_ecliptic) };
}

/* The right ascension now on the meridian: the sun's, plus the turn since solar noon. */
static double sidereal_angle_rad(double calendar_day, double sun_longitude_rad) {
    const Equatorial sun = equatorial_of_ecliptic(sun_longitude_rad, 0.0);
    return sun.right_ascension_rad + CELESTIAL_TAU * (calendar_day - SOLAR_NOON_DAY_FRACTION);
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

static double next_climb_through_zero(double from_day, double latitude_rad, Climb climb) {
    for (int32_t step = 0; step < CROSSING_SCAN_STEPS; step++) {
        const double below_day = from_day + step * CROSSING_SCAN_STEP_DAYS;
        const double above_day = below_day + CROSSING_SCAN_STEP_DAYS;
        if (climb(below_day, latitude_rad) < 0.0 && climb(above_day, latitude_rad) >= 0.0) {
            return zero_in_scan_step(below_day, latitude_rad, climb);
        }
    }
    return NAN;
}

static double zero_in_scan_step(double below_day, double latitude_rad, Climb climb) {
    double above_day = below_day + CROSSING_SCAN_STEP_DAYS;
    for (int32_t halving = 0; halving < CROSSING_BISECTIONS; halving++) {
        const double middle_day = 0.5 * (below_day + above_day);
        if (climb(middle_day, latitude_rad) < 0.0) {
            below_day = middle_day;
        } else {
            above_day = middle_day;
        }
    }
    return above_day;
}

static double height_above_horizon(double calendar_day, double latitude_rad) {
    return (double)moon_direction(calendar_day, latitude_rad).z;
}

static double depth_below_horizon(double calendar_day, double latitude_rad) {
    return -(double)moon_direction(calendar_day, latitude_rad).z;
}

/* Negative while the moon is east of the meridian and still climbing, positive once it is west
 * of it; the other zero, under the pole, is passed going down. */
static double reach_west_of_meridian(double calendar_day, double latitude_rad) {
    return -(double)moon_direction(calendar_day, latitude_rad).x;
}
