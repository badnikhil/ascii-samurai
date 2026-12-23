/* The sun ephemeris (src/sun.c) and the sky geometry it stands on (src/celestial.h), against
 * analytical values and against the published sun data for Kyoto in 2026. */
#include <math.h>
#include <stdbool.h>

#include "celestial.h"
#include "check.h"
#include "clock.h"
#include "sun.h"

#define HOUR_S 3600.0
#define MINUTE_S 60.0
#define DAY_S (24.0 * HOUR_S)
#define NOON_S (12.0 * HOUR_S)
#define YEAR_DAYS 365
/* the clock's seasons begin on these days, so the tests below also hold the seasons to the sun */
#define JUNE_SOLSTICE_DAY CLOCK_SUMMER_FIRST_DAY     /* 21 June */
#define DECEMBER_SOLSTICE_DAY CLOCK_WINTER_FIRST_DAY /* 21 December */
#define MARCH_EQUINOX_DAY CLOCK_SPRING_FIRST_DAY     /* 20 March */
#define SEPTEMBER_EQUINOX_DAY CLOCK_AUTUMN_FIRST_DAY /* 23 September */
#define SITE_LATITUDE_DEG 35.0
#define OBLIQUITY_DEG 23.44
#define POST_HEIGHT_M 2.0f
#define HORIZON_ALTITUDE_DEG (-50.0 / 60.0) /* 34 arcminutes of refraction + 16 of radius */
#define EQUATOR_LATITUDE_RAD 0.0
#define ARCTIC_LATITUDE_RAD (80.0 * CELESTIAL_RAD_PER_DEG)

/* Against the real sun the ephemeris has to be right to 0.2 deg and 2 minutes; values with an
 * analytical answer are checked tighter. */
#define ANGLE_TOLERANCE_DEG 0.2
#define TIME_TOLERANCE_S (2.0 * MINUTE_S)
#define EXACT_ANGLE_TOLERANCE_DEG 0.01
#define AZIMUTH_TOLERANCE_DEG 1.0
#define SHADOW_TOLERANCE_M 0.01
#define UNIT_LENGTH_TOLERANCE 1e-6
#define FLOAT_ANGLE_TOLERANCE_RAD 1e-6

typedef struct {
    int32_t day_of_year;
    double day_length_s;
    double noon_altitude_deg, sunrise_azimuth_deg, sunset_azimuth_deg;
} PublishedDay;

/* timeanddate.com, sun in Kyoto (35.01 N), 2026: day length to the second, the rest as printed
 * (altitude to 0.1 deg, azimuths to 1 deg). */
static const PublishedDay KYOTO_2026[] = {
    { 74, 11 * HOUR_S + 55 * MINUTE_S + 49, 52.8, 92, 268 },  /* 15 March */
    { 76, 12 * HOUR_S + 0 * MINUTE_S + 15, 53.6, 91, 269 },   /* 17 March */
    { 79, 12 * HOUR_S + 6 * MINUTE_S + 53, 54.8, 90, 270 },   /* 20 March */
    { 81, 12 * HOUR_S + 11 * MINUTE_S + 19, 55.6, 89, 271 },  /* 22 March */
    { 172, 14 * HOUR_S + 30 * MINUTE_S + 51, 78.4, 60, 300 }, /* 21 June */
    { 264, 12 * HOUR_S + 12 * MINUTE_S + 1, 55.7, 88, 271 },  /* 21 September */
    { 266, 12 * HOUR_S + 7 * MINUTE_S + 40, 54.9, 89, 270 },  /* 23 September */
    { 269, 12 * HOUR_S + 1 * MINUTE_S + 8, 53.8, 91, 269 },   /* 26 September */
    { 355, 9 * HOUR_S + 48 * MINUTE_S + 2, 31.6, 118, 242 },  /* 21 December */
};
#define KYOTO_2026_DAYS ((int32_t)(sizeof KYOTO_2026 / sizeof KYOTO_2026[0]))

static double degrees(double radians) {
    return radians / CELESTIAL_RAD_PER_DEG;
}

static double noon_altitude_deg(int32_t day_of_year) {
    return degrees((double)sun_altitude_rad(day_of_year, NOON_S, SITE_LATITUDE_RAD));
}

static double azimuth_deg(int32_t day_of_year, double day_s) {
    Vec3 direction = sun_direction(day_of_year, day_s, SITE_LATITUDE_RAD);
    return degrees((double)celestial_azimuth_rad(direction));
}

TEST(celestial_pole_stands_at_the_latitude) {
    Vec3 pole = celestial_direction(CELESTIAL_TAU / 4.0, 1.0, SITE_LATITUDE_RAD);
    CHECK_NEAR(degrees((double)celestial_altitude_rad(pole)), SITE_LATITUDE_DEG,
               EXACT_ANGLE_TOLERANCE_DEG);
    CHECK_NEAR(pole.x, 0.0, UNIT_LENGTH_TOLERANCE); /* due north */
    CHECK(pole.y > 0.0f);
}

TEST(celestial_equator_rises_east_and_sets_west) {
    double quarter_turn = CELESTIAL_TAU / 4.0;
    Vec3 rising = celestial_direction(0.0, -quarter_turn, SITE_LATITUDE_RAD);
    Vec3 highest = celestial_direction(0.0, 0.0, SITE_LATITUDE_RAD);
    Vec3 setting = celestial_direction(0.0, quarter_turn, SITE_LATITUDE_RAD);
    /* six hours before the meridian due east, six hours after it due west */
    CHECK_NEAR((double)rising.x, 1.0, UNIT_LENGTH_TOLERANCE);
    CHECK_NEAR((double)setting.x, -1.0, UNIT_LENGTH_TOLERANCE);
    CHECK_NEAR(degrees((double)celestial_altitude_rad(highest)), 90.0 - SITE_LATITUDE_DEG,
               EXACT_ANGLE_TOLERANCE_DEG);
    CHECK_NEAR(degrees((double)celestial_azimuth_rad(highest)), 180.0, EXACT_ANGLE_TOLERANCE_DEG);
}

TEST(azimuth_is_a_compass_bearing) {
    const Vec3 north = { 0, 1, 0 }, east = { 1, 0, 0 }, west = { -1, 0, 0 };
    CHECK_NEAR((double)celestial_azimuth_rad(north), 0.0, FLOAT_ANGLE_TOLERANCE_RAD);
    CHECK_NEAR((double)celestial_azimuth_rad(east), CELESTIAL_TAU / 4.0, FLOAT_ANGLE_TOLERANCE_RAD);
    CHECK_NEAR((double)celestial_azimuth_rad(west), CELESTIAL_TAU * 0.75,
               FLOAT_ANGLE_TOLERANCE_RAD);
}

TEST(june_solstice_is_at_noon_on_day_172) {
    double longitude_deg = degrees(sun_ecliptic_longitude_rad(JUNE_SOLSTICE_DAY, NOON_S));
    double declination_deg = degrees((double)sun_declination_rad(JUNE_SOLSTICE_DAY, NOON_S));
    CHECK_NEAR(longitude_deg, 90.0, EXACT_ANGLE_TOLERANCE_DEG);
    CHECK_NEAR(declination_deg, OBLIQUITY_DEG, EXACT_ANGLE_TOLERANCE_DEG);
}

/* A declination that is a plain cosine of the day number lands both equinoxes two to three days
 * off: the orbit's eccentricity makes the summer half of the year 7.5 days longer than the
 * winter half. */
TEST(equinoxes_fall_on_their_calendar_days) {
    CHECK(sun_declination_rad(MARCH_EQUINOX_DAY - 1, NOON_S) < 0.0f); /* south on 19 March */
    CHECK(sun_declination_rad(MARCH_EQUINOX_DAY + 1, NOON_S) > 0.0f); /* north on 21 March */
    CHECK(sun_declination_rad(SEPTEMBER_EQUINOX_DAY - 1, NOON_S) >
          0.0f); /* north on 22 September */
    CHECK(sun_declination_rad(SEPTEMBER_EQUINOX_DAY + 1, NOON_S) <
          0.0f); /* south on 24 September */
}

/* The equinoxes of 2026, 20 March 14:46 UT and 23 September 00:05 UT, are 186.39 days apart; in a
 * year of 365 instead of 365.2422 days that is 186.26. Half a year would be 182.5: the rest is
 * the eccentricity of the orbit. */
TEST(sun_is_north_of_the_equator_for_186_days) {
    int32_t hours_north = 0;
    for (int32_t hour = 0; hour < YEAR_DAYS * 24; hour++) {
        hours_north += sun_declination_rad(1, hour * HOUR_S) > 0.0f;
    }
    CHECK_NEAR(hours_north / 24.0, 186.26, 0.1);
}

TEST(time_carries_across_midnight_and_new_year) {
    double evening_s = 20.0 * HOUR_S;
    Vec3 same_day = sun_direction(JUNE_SOLSTICE_DAY, evening_s, SITE_LATITUDE_RAD);
    Vec3 from_next_day = sun_direction(JUNE_SOLSTICE_DAY + 1, evening_s - DAY_S, SITE_LATITUDE_RAD);
    CHECK_NEAR(from_next_day.x, same_day.x, UNIT_LENGTH_TOLERANCE);
    CHECK_NEAR(from_next_day.z, same_day.z, UNIT_LENGTH_TOLERANCE);
    CHECK_NEAR(sun_ecliptic_longitude_rad(YEAR_DAYS, DAY_S), sun_ecliptic_longitude_rad(1, 0.0),
               FLOAT_ANGLE_TOLERANCE_RAD);
}

TEST(solstice_noon_altitudes) {
    CHECK_NEAR(noon_altitude_deg(JUNE_SOLSTICE_DAY), 90.0 - SITE_LATITUDE_DEG + OBLIQUITY_DEG,
               EXACT_ANGLE_TOLERANCE_DEG);
    CHECK_NEAR(noon_altitude_deg(DECEMBER_SOLSTICE_DAY), 90.0 - SITE_LATITUDE_DEG - OBLIQUITY_DEG,
               EXACT_ANGLE_TOLERANCE_DEG);
}

TEST(post_shadows_at_solstice_noons) {
    Vec3 june = sun_direction(JUNE_SOLSTICE_DAY, NOON_S, SITE_LATITUDE_RAD);
    Vec3 december = sun_direction(DECEMBER_SOLSTICE_DAY, NOON_S, SITE_LATITUDE_RAD);
    Vec2 short_shadow = celestial_shadow_m(june, POST_HEIGHT_M);
    Vec2 long_shadow = celestial_shadow_m(december, POST_HEIGHT_M);
    CHECK_NEAR(short_shadow.y, 0.41, SHADOW_TOLERANCE_M); /* + y: both point north */
    CHECK_NEAR(short_shadow.x, 0.0, SHADOW_TOLERANCE_M);
    CHECK_NEAR(long_shadow.y, 3.26, SHADOW_TOLERANCE_M);
    CHECK_NEAR(long_shadow.x, 0.0, SHADOW_TOLERANCE_M);
}

TEST(direction_is_unit_length) {
    int32_t hours_off = 0; /* counted so that a NaN is off too */
    for (int32_t day = 1; day <= YEAR_DAYS; day++) {
        for (double day_s = 0.0; day_s < DAY_S; day_s += HOUR_S) {
            Vec3 d = sun_direction(day, day_s, SITE_LATITUDE_RAD);
            double length = sqrt((double)(d.x * d.x + d.y * d.y + d.z * d.z));
            hours_off += !(fabs(length - 1.0) <= UNIT_LENGTH_TOLERANCE);
        }
    }
    CHECK_INT(hours_off, 0);
}

/* Morning and afternoon mirror each other except for the declination's drift between them,
 * and an altitude never changes faster than the declination does. */
TEST(altitude_is_symmetric_about_noon) {
    int32_t pairs_off = 0;
    for (int32_t day = 1; day <= YEAR_DAYS; day++) {
        for (double offset_s = HOUR_S; offset_s <= NOON_S; offset_s += HOUR_S) {
            double before = (double)sun_altitude_rad(day, NOON_S - offset_s, SITE_LATITUDE_RAD);
            double after = (double)sun_altitude_rad(day, NOON_S + offset_s, SITE_LATITUDE_RAD);
            double drift = (double)sun_declination_rad(day, NOON_S + offset_s) -
                           (double)sun_declination_rad(day, NOON_S - offset_s);
            pairs_off += !(fabs(after - before) <= fabs(drift) + FLOAT_ANGLE_TOLERANCE_RAD);
        }
    }
    CHECK_INT(pairs_off, 0);
    /* at the solstice the declination stands still */
    double morning = (double)sun_altitude_rad(JUNE_SOLSTICE_DAY, 9.0 * HOUR_S, SITE_LATITUDE_RAD);
    double evening = (double)sun_altitude_rad(JUNE_SOLSTICE_DAY, 15.0 * HOUR_S, SITE_LATITUDE_RAD);
    CHECK_NEAR(degrees(morning), degrees(evening), EXACT_ANGLE_TOLERANCE_DEG);
}

TEST(noon_sun_is_due_south_all_year) {
    int32_t days_not_south = 0;
    for (int32_t day = 1; day <= YEAR_DAYS; day++) {
        Vec3 noon = sun_direction(day, NOON_S, SITE_LATITUDE_RAD);
        days_not_south += !(noon.y < 0.0f && fabs((double)noon.x) <= UNIT_LENGTH_TOLERANCE);
    }
    CHECK_INT(days_not_south, 0);
}

/* With the sun's centre on a horizon without air this would be 04:49 at 61 deg. Refraction and
 * the disc's radius make the day 10 minutes longer, as the published 14:30:51 shows. */
TEST(sunrise_on_the_june_solstice) {
    double sunrise = sunrise_s(JUNE_SOLSTICE_DAY, SITE_LATITUDE_RAD);
    double sunset = sunset_s(JUNE_SOLSTICE_DAY, SITE_LATITUDE_RAD);
    double published_sunrise_s = 4.0 * HOUR_S + 44.0 * MINUTE_S + 35.0; /* noon - 14:30:51 / 2 */
    CHECK_NEAR(sunrise, published_sunrise_s, TIME_TOLERANCE_S);
    CHECK_NEAR(azimuth_deg(JUNE_SOLSTICE_DAY, sunrise), 60.3, ANGLE_TOLERANCE_DEG);
    CHECK_NEAR(azimuth_deg(JUNE_SOLSTICE_DAY, sunset), 360.0 - 60.3, ANGLE_TOLERANCE_DEG);
}

TEST(sun_is_at_the_horizon_altitude_at_rise_and_set) {
    int32_t days_off_the_horizon = 0, days_out_of_order = 0;
    for (int32_t day = 1; day <= YEAR_DAYS; day++) {
        double sunrise = sunrise_s(day, SITE_LATITUDE_RAD);
        double sunset = sunset_s(day, SITE_LATITUDE_RAD);
        double at_rise_deg = degrees((double)sun_altitude_rad(day, sunrise, SITE_LATITUDE_RAD));
        double at_set_deg = degrees((double)sun_altitude_rad(day, sunset, SITE_LATITUDE_RAD));
        days_off_the_horizon += !(fabs(at_rise_deg - HORIZON_ALTITUDE_DEG) <= 0.001 &&
                                  fabs(at_set_deg - HORIZON_ALTITUDE_DEG) <= 0.001);
        days_out_of_order += !(sunrise < NOON_S && NOON_S < sunset);
    }
    CHECK_INT(days_off_the_horizon, 0);
    CHECK_INT(days_out_of_order, 0);
}

TEST(equinox_day_is_twelve_hours_and_rises_due_east) {
    double sunrise = sunrise_s(MARCH_EQUINOX_DAY, SITE_LATITUDE_RAD);
    CHECK_NEAR(sun_day_length_s(MARCH_EQUINOX_DAY, SITE_LATITUDE_RAD), 12.0 * HOUR_S,
               10.0 * MINUTE_S);
    CHECK_NEAR(azimuth_deg(MARCH_EQUINOX_DAY, sunrise), 90.0, AZIMUTH_TOLERANCE_DEG);
}

TEST(day_length_follows_the_seasons) {
    int32_t days_against_the_season = 0;
    for (int32_t day = 1; day < YEAR_DAYS; day++) {
        double change_s =
            sun_day_length_s(day + 1, SITE_LATITUDE_RAD) - sun_day_length_s(day, SITE_LATITUDE_RAD);
        bool lengthening = day < JUNE_SOLSTICE_DAY || day >= DECEMBER_SOLSTICE_DAY;
        days_against_the_season += lengthening ? change_s < 0.0 : change_s > 0.0;
    }
    CHECK_INT(days_against_the_season, 0);
    CHECK_NEAR(sun_day_length_s(JUNE_SOLSTICE_DAY, SITE_LATITUDE_RAD),
               14.0 * HOUR_S + 31.0 * MINUTE_S, TIME_TOLERANCE_S);
    CHECK_NEAR(sun_day_length_s(DECEMBER_SOLSTICE_DAY, SITE_LATITUDE_RAD),
               9.0 * HOUR_S + 48.0 * MINUTE_S, TIME_TOLERANCE_S);
}

TEST(matches_published_days_for_kyoto) {
    for (int32_t i = 0; i < KYOTO_2026_DAYS; i++) {
        const PublishedDay *day = &KYOTO_2026[i];
        int32_t n = day->day_of_year;
        double sunrise = sunrise_s(n, SITE_LATITUDE_RAD), sunset = sunset_s(n, SITE_LATITUDE_RAD);
        CHECK_NEAR(sunset - sunrise, day->day_length_s, TIME_TOLERANCE_S);
        CHECK_NEAR(noon_altitude_deg(n), day->noon_altitude_deg, ANGLE_TOLERANCE_DEG);
        CHECK_NEAR(azimuth_deg(n, sunrise), day->sunrise_azimuth_deg, AZIMUTH_TOLERANCE_DEG);
        CHECK_NEAR(azimuth_deg(n, sunset), day->sunset_azimuth_deg, AZIMUTH_TOLERANCE_DEG);
    }
}

/* On the equator at the June solstice the sun crosses the meridian 23.44 deg north of the zenith.
 * cos H = sin(-50') / cos(23.44 deg) puts the horizon at 90.908 deg of hour angle: 43636 s of day,
 * 12 hours and the 7 minutes that refraction and the disc add. */
TEST(equator_sees_the_june_sun_in_the_north) {
    Vec3 noon = sun_direction(JUNE_SOLSTICE_DAY, NOON_S, EQUATOR_LATITUDE_RAD);
    CHECK_NEAR(degrees((double)celestial_altitude_rad(noon)), 90.0 - OBLIQUITY_DEG,
               EXACT_ANGLE_TOLERANCE_DEG);
    CHECK_NEAR(noon.x, 0.0, UNIT_LENGTH_TOLERANCE);
    CHECK(noon.y > 0.0f);
    CHECK_NEAR(sun_day_length_s(JUNE_SOLSTICE_DAY, EQUATOR_LATITUDE_RAD), 43636.0, 1.0);
}

TEST(polar_day_and_night_have_no_crossing) {
    CHECK_NEAR(sun_day_length_s(JUNE_SOLSTICE_DAY, ARCTIC_LATITUDE_RAD), DAY_S, 0.0);
    CHECK_NEAR(sun_day_length_s(DECEMBER_SOLSTICE_DAY, ARCTIC_LATITUDE_RAD), 0.0, 0.0);
    CHECK_NEAR(sunrise_s(DECEMBER_SOLSTICE_DAY, ARCTIC_LATITUDE_RAD), NOON_S, 0.0); /* not NaN */
}
