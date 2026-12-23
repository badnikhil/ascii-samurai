#include "sun.h"

#include <math.h>

/* The calendar, as the sim clock counts it. */
#define DAY_S 86400.0
#define NOON_S (DAY_S / 2.0)
#define YEAR_DAYS 365.0

/* The Earth's orbit. Eccentricity and longitude of perihelion are those of the Astronomical
 * Almanac's low-precision solar coordinates (R = 1.00014 - 0.01671 cos g; L - g = 282.93 deg
 * at J2000, rising 0.0172 deg a year, taken for 2026). */
#define ORBIT_ECCENTRICITY 0.01671
#define PERIHELION_LONGITUDE_RAD (283.39 * CELESTIAL_RAD_PER_DEG)
/* Days from the start of the year to perihelion (4 January, 00:43). Set so that the June
 * solstice falls at noon on day 172, the calendar's solstice day; the real mean anomaly passes
 * zero on 4 January 2026 at 03:13 Kyoto time. */
#define PERIHELION_YEAR_DAY 3.03

/* A rise or set time is found with the declination at noon, then corrected with the declination
 * at the time found. The first answer leaves the sun up to 0.06 deg off the horizon altitude at
 * 35 N (the declination moves up to 0.4 deg a day); the correction brings that to 0.00005 deg
 * (0.0003 deg at 65 N).
 * ponytail: on a day the sun only grazes the horizon (inside the polar circles) two passes may
 * not settle; solve the crossing by bisection if a polar site is ever used. */
#define HORIZON_PASSES 2

static double year_day(int32_t day_of_year, double day_s);
static double equation_of_centre_rad(double mean_anomaly_rad);
static double solar_declination_rad(int32_t day_of_year, double day_s);
static double hour_angle_rad(double day_s);
static double horizon_crossing_s(int32_t day_of_year, double latitude_rad, double hour_angle_sign);
static double horizon_hour_angle_rad(double declination_rad, double latitude_rad);

double sun_ecliptic_longitude_rad(int32_t day_of_year, double day_s) {
    double days_since_perihelion = year_day(day_of_year, day_s) - PERIHELION_YEAR_DAY;
    double mean_anomaly = CELESTIAL_TAU * days_since_perihelion / YEAR_DAYS;
    double longitude =
        fmod(mean_anomaly + equation_of_centre_rad(mean_anomaly) + PERIHELION_LONGITUDE_RAD,
             CELESTIAL_TAU);
    return longitude < 0.0 ? longitude + CELESTIAL_TAU : longitude;
}

static double year_day(int32_t day_of_year, double day_s) { /* 0 as 1 January begins */
    return (double)(day_of_year - 1) + day_s / DAY_S;
}

/* How far the sun runs ahead of a sun moving at constant speed: Kepler's equation to second
 * order in the eccentricity, 1.915 deg sin g + 0.020 deg sin 2g. */
static double equation_of_centre_rad(double mean_anomaly_rad) {
    return 2.0 * ORBIT_ECCENTRICITY * sin(mean_anomaly_rad) +
           1.25 * ORBIT_ECCENTRICITY * ORBIT_ECCENTRICITY * sin(2.0 * mean_anomaly_rad);
}

float sun_declination_rad(int32_t day_of_year, double day_s) {
    return (float)solar_declination_rad(day_of_year, day_s);
}

static double solar_declination_rad(int32_t day_of_year, double day_s) {
    double longitude = sun_ecliptic_longitude_rad(day_of_year, day_s);
    return asin(sin(CELESTIAL_OBLIQUITY_RAD) * sin(longitude));
}

Vec3 sun_direction(int32_t day_of_year, double day_s, double latitude_rad) {
    return celestial_direction(solar_declination_rad(day_of_year, day_s), hour_angle_rad(day_s),
                               latitude_rad);
}

static double hour_angle_rad(double day_s) { /* one turn per day, 0 at noon */
    return CELESTIAL_TAU * (day_s - NOON_S) / DAY_S;
}

float sun_altitude_rad(int32_t day_of_year, double day_s, double latitude_rad) {
    return celestial_altitude_rad(sun_direction(day_of_year, day_s, latitude_rad));
}

double sunrise_s(int32_t day_of_year, double latitude_rad) {
    return horizon_crossing_s(day_of_year, latitude_rad, -1.0);
}

double sunset_s(int32_t day_of_year, double latitude_rad) {
    return horizon_crossing_s(day_of_year, latitude_rad, 1.0);
}

double sun_day_length_s(int32_t day_of_year, double latitude_rad) {
    return sunset_s(day_of_year, latitude_rad) - sunrise_s(day_of_year, latitude_rad);
}

static double horizon_crossing_s(int32_t day_of_year, double latitude_rad, double hour_angle_sign) {
    double day_s = NOON_S;
    for (int32_t pass = 0; pass < HORIZON_PASSES; pass++) {
        double hour_angle =
            horizon_hour_angle_rad(solar_declination_rad(day_of_year, day_s), latitude_rad);
        day_s = NOON_S + hour_angle_sign * hour_angle / CELESTIAL_TAU * DAY_S;
    }
    return day_s;
}

/* Hour angle at which a sun of this declination stands at SUN_HORIZON_ALTITUDE_RAD, from
 * sin(alt) = sin(lat) sin(decl) + cos(lat) cos(decl) cos(H). Clamped to 0 where the sun stays
 * below that altitude all day and to pi where it stays above. */
static double horizon_hour_angle_rad(double declination_rad, double latitude_rad) {
    double cos_hour_angle =
        (sin(SUN_HORIZON_ALTITUDE_RAD) - sin(latitude_rad) * sin(declination_rad)) /
        (cos(latitude_rad) * cos(declination_rad));
    return acos(fmax(-1.0, fmin(1.0, cos_hour_angle)));
}
