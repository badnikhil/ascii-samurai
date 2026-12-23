/* The sun ephemeris (src/sun.c), the sky geometry it stands on (src/celestial.h) and the day
 * table (src/sun_table.c), against analytical values and against the published sun data for
 * Kyoto in 2026. */
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "celestial.h"
#include "check.h"
#include "selftest.h"
#include "sun.h"
#include "sun_table.h"

#define HOUR_S 3600.0
#define MINUTE_S 60.0
#define DAY_S (24.0 * HOUR_S)
#define NOON_S (12.0 * HOUR_S)
#define YEAR_DAYS 365
#define JUNE_SOLSTICE_DAY 172     /* 21 June */
#define DECEMBER_SOLSTICE_DAY 355 /* 21 December */
#define MARCH_EQUINOX_DAY 79      /* 20 March */
#define SEPTEMBER_EQUINOX_DAY 266 /* 23 September */
#define SITE_LATITUDE_DEG 35.0
#define OBLIQUITY_DEG 23.44
#define POST_HEIGHT_M 2.0f
#define ARCTIC_LATITUDE_RAD (80.0 * CELESTIAL_RAD_PER_DEG)

/* Against the real sun the ephemeris has to be right to 0.2 deg and 2 minutes; values with an
 * analytical answer are checked tighter. */
#define ANGLE_TOLERANCE_DEG 0.2
#define TIME_TOLERANCE_S (2.0 * MINUTE_S)
#define EXACT_ANGLE_TOLERANCE_DEG 0.01
#define AZIMUTH_TOLERANCE_DEG 1.0
#define SHADOW_TOLERANCE_M 0.01f
#define UNIT_LENGTH_TOLERANCE 1e-6
#define FLOAT_ANGLE_TOLERANCE_RAD 1e-6

typedef struct {
    const char *date;
    int32_t day_of_year;
    double day_length_s;
    double noon_altitude_deg, sunrise_azimuth_deg, sunset_azimuth_deg;
} PublishedDay;

/* timeanddate.com, sun in Kyoto (35.01 N), 2026: day length to the second, the rest as printed
 * (altitude to 0.1 deg, azimuths to 1 deg). */
static const PublishedDay KYOTO_2026[] = {
    { "15 March", 74, 11 * HOUR_S + 55 * MINUTE_S + 49, 52.8, 92, 268 },
    { "17 March", 76, 12 * HOUR_S + 0 * MINUTE_S + 15, 53.6, 91, 269 },
    { "20 March", 79, 12 * HOUR_S + 6 * MINUTE_S + 53, 54.8, 90, 270 },
    { "22 March", 81, 12 * HOUR_S + 11 * MINUTE_S + 19, 55.6, 89, 271 },
    { "21 June", 172, 14 * HOUR_S + 30 * MINUTE_S + 51, 78.4, 60, 300 },
    { "21 September", 264, 12 * HOUR_S + 12 * MINUTE_S + 1, 55.7, 88, 271 },
    { "23 September", 266, 12 * HOUR_S + 7 * MINUTE_S + 40, 54.9, 89, 270 },
    { "26 September", 269, 12 * HOUR_S + 1 * MINUTE_S + 8, 53.8, 91, 269 },
    { "21 December", 355, 9 * HOUR_S + 48 * MINUTE_S + 2, 31.6, 118, 242 },
};
#define KYOTO_2026_DAYS ((int32_t)(sizeof KYOTO_2026 / sizeof KYOTO_2026[0]))

static double degrees(double radians) {
    return radians / CELESTIAL_RAD_PER_DEG;
}

static bool near(double actual, double expected, double tolerance) {
    return fabs(actual - expected) <= tolerance;
}

static double noon_altitude_deg(int32_t day_of_year) {
    return degrees((double)sun_altitude_rad(day_of_year, NOON_S, SITE_LATITUDE_RAD));
}

static double azimuth_deg(int32_t day_of_year, double day_s) {
    Vec3 direction = sun_direction(day_of_year, day_s, SITE_LATITUDE_RAD);
    return degrees((double)celestial_azimuth_rad(direction));
}

static int32_t test_celestial_pole_stands_at_the_latitude(void) {
    int32_t failures = 0;
    Vec3 pole = celestial_direction(CELESTIAL_TAU / 4.0, 1.0, SITE_LATITUDE_RAD);
    CHECK(near(degrees((double)celestial_altitude_rad(pole)), SITE_LATITUDE_DEG,
               EXACT_ANGLE_TOLERANCE_DEG),
          "the celestial pole is as high as the latitude");
    CHECK(near((double)pole.x, 0.0, UNIT_LENGTH_TOLERANCE) && pole.y > 0.0f,
          "the celestial pole is due north");
    return failures;
}

static int32_t test_celestial_equator_rises_east_and_sets_west(void) {
    int32_t failures = 0;
    double quarter_turn = CELESTIAL_TAU / 4.0;
    Vec3 rising = celestial_direction(0.0, -quarter_turn, SITE_LATITUDE_RAD);
    Vec3 highest = celestial_direction(0.0, 0.0, SITE_LATITUDE_RAD);
    Vec3 setting = celestial_direction(0.0, quarter_turn, SITE_LATITUDE_RAD);
    CHECK(near((double)rising.x, 1.0, UNIT_LENGTH_TOLERANCE), "six hours before transit: east");
    CHECK(near((double)setting.x, -1.0, UNIT_LENGTH_TOLERANCE), "six hours after transit: west");
    CHECK(near(degrees((double)celestial_altitude_rad(highest)), 90.0 - SITE_LATITUDE_DEG,
               EXACT_ANGLE_TOLERANCE_DEG),
          "the equator crosses the meridian at 90 deg minus the latitude");
    CHECK(near(degrees((double)celestial_azimuth_rad(highest)), 180.0, EXACT_ANGLE_TOLERANCE_DEG),
          "and does so due south");
    return failures;
}

static int32_t test_azimuth_is_a_compass_bearing(void) {
    int32_t failures = 0;
    const Vec3 north = { 0, 1, 0 }, east = { 1, 0, 0 }, west = { -1, 0, 0 };
    CHECK(near((double)celestial_azimuth_rad(north), 0.0, FLOAT_ANGLE_TOLERANCE_RAD), "north is 0");
    CHECK(near((double)celestial_azimuth_rad(east), CELESTIAL_TAU / 4.0, FLOAT_ANGLE_TOLERANCE_RAD),
          "east is a quarter turn");
    CHECK(
        near((double)celestial_azimuth_rad(west), CELESTIAL_TAU * 0.75, FLOAT_ANGLE_TOLERANCE_RAD),
        "west is three quarters of a turn, not minus a quarter");
    return failures;
}

static int32_t test_june_solstice_is_at_noon_on_day_172(void) {
    int32_t failures = 0;
    double longitude_deg = degrees(sun_ecliptic_longitude_rad(JUNE_SOLSTICE_DAY, NOON_S));
    double declination_deg = degrees((double)sun_declination_rad(JUNE_SOLSTICE_DAY, NOON_S));
    CHECK(near(longitude_deg, 90.0, EXACT_ANGLE_TOLERANCE_DEG), "longitude 90 deg at the solstice");
    CHECK(near(declination_deg, OBLIQUITY_DEG, EXACT_ANGLE_TOLERANCE_DEG),
          "declination equals the obliquity at the solstice");
    return failures;
}

/* A declination that is a plain cosine of the day number lands both equinoxes two to three days
 * off: the orbit's eccentricity makes the summer half of the year 7.5 days longer than the
 * winter half. */
static int32_t test_equinoxes_fall_on_their_calendar_days(void) {
    int32_t failures = 0;
    CHECK(sun_declination_rad(MARCH_EQUINOX_DAY - 1, NOON_S) < 0.0f, "south on 19 March");
    CHECK(sun_declination_rad(MARCH_EQUINOX_DAY + 1, NOON_S) > 0.0f, "north on 21 March");
    CHECK(sun_declination_rad(SEPTEMBER_EQUINOX_DAY - 1, NOON_S) > 0.0f, "north on 22 September");
    CHECK(sun_declination_rad(SEPTEMBER_EQUINOX_DAY + 1, NOON_S) < 0.0f, "south on 24 September");
    return failures;
}

static int32_t test_time_carries_across_midnight_and_new_year(void) {
    int32_t failures = 0;
    double evening_s = 20.0 * HOUR_S;
    Vec3 same_day = sun_direction(JUNE_SOLSTICE_DAY, evening_s, SITE_LATITUDE_RAD);
    Vec3 from_next_day = sun_direction(JUNE_SOLSTICE_DAY + 1, evening_s - DAY_S, SITE_LATITUDE_RAD);
    CHECK(near((double)same_day.x, (double)from_next_day.x, UNIT_LENGTH_TOLERANCE) &&
              near((double)same_day.z, (double)from_next_day.z, UNIT_LENGTH_TOLERANCE),
          "20:00 today is minus 04:00 tomorrow");
    CHECK(near(sun_ecliptic_longitude_rad(YEAR_DAYS, DAY_S), sun_ecliptic_longitude_rad(1, 0.0),
               FLOAT_ANGLE_TOLERANCE_RAD),
          "the year closes: the end of day 365 is the start of day 1");
    return failures;
}

static int32_t test_solstice_noon_altitudes(void) {
    int32_t failures = 0;
    CHECK(near(noon_altitude_deg(JUNE_SOLSTICE_DAY), 90.0 - SITE_LATITUDE_DEG + OBLIQUITY_DEG,
               EXACT_ANGLE_TOLERANCE_DEG),
          "day 172 noon altitude is 78.44 deg");
    CHECK(near(noon_altitude_deg(DECEMBER_SOLSTICE_DAY), 90.0 - SITE_LATITUDE_DEG - OBLIQUITY_DEG,
               EXACT_ANGLE_TOLERANCE_DEG),
          "day 355 noon altitude is 31.56 deg");
    return failures;
}

static int32_t test_post_shadows_at_solstice_noons(void) {
    int32_t failures = 0;
    Vec3 june = sun_direction(JUNE_SOLSTICE_DAY, NOON_S, SITE_LATITUDE_RAD);
    Vec3 december = sun_direction(DECEMBER_SOLSTICE_DAY, NOON_S, SITE_LATITUDE_RAD);
    Vec2 short_shadow = celestial_shadow_m(june, POST_HEIGHT_M);
    Vec2 long_shadow = celestial_shadow_m(december, POST_HEIGHT_M);
    CHECK(fabsf(short_shadow.y - 0.41f) <= SHADOW_TOLERANCE_M, "2 m post, day 172 noon: 0.41 m");
    CHECK(fabsf(long_shadow.y - 3.26f) <= SHADOW_TOLERANCE_M, "2 m post, day 355 noon: 3.26 m");
    CHECK(fabsf(short_shadow.x) <= SHADOW_TOLERANCE_M && fabsf(long_shadow.x) <= SHADOW_TOLERANCE_M,
          "both shadows point north");
    return failures;
}

static int32_t test_direction_is_unit_length(void) {
    int32_t failures = 0;
    double worst = 0.0;
    for (int32_t day = 1; day <= YEAR_DAYS; day++) {
        for (double day_s = 0.0; day_s < DAY_S; day_s += HOUR_S) {
            Vec3 d = sun_direction(day, day_s, SITE_LATITUDE_RAD);
            double length = sqrt((double)(d.x * d.x + d.y * d.y + d.z * d.z));
            worst = fmax(worst, fabs(length - 1.0));
        }
    }
    CHECK(worst <= UNIT_LENGTH_TOLERANCE, "every hour of every day");
    return failures;
}

/* Morning and afternoon mirror each other except for the declination's drift between them,
 * and an altitude never changes faster than the declination does. */
static int32_t test_altitude_is_symmetric_about_noon(void) {
    int32_t failures = 0;
    double worst_excess = 0.0;
    for (int32_t day = 1; day <= YEAR_DAYS; day++) {
        for (double offset_s = HOUR_S; offset_s <= NOON_S; offset_s += HOUR_S) {
            double before = (double)sun_altitude_rad(day, NOON_S - offset_s, SITE_LATITUDE_RAD);
            double after = (double)sun_altitude_rad(day, NOON_S + offset_s, SITE_LATITUDE_RAD);
            double drift = (double)sun_declination_rad(day, NOON_S + offset_s) -
                           (double)sun_declination_rad(day, NOON_S - offset_s);
            worst_excess = fmax(worst_excess, fabs(after - before) - fabs(drift));
        }
    }
    CHECK(worst_excess <= FLOAT_ANGLE_TOLERANCE_RAD, "mirror within the declination drift");
    double morning = (double)sun_altitude_rad(JUNE_SOLSTICE_DAY, 9.0 * HOUR_S, SITE_LATITUDE_RAD);
    double evening = (double)sun_altitude_rad(JUNE_SOLSTICE_DAY, 15.0 * HOUR_S, SITE_LATITUDE_RAD);
    CHECK(near(degrees(morning), degrees(evening), EXACT_ANGLE_TOLERANCE_DEG),
          "09:00 and 15:00 agree at the solstice, where the declination stands still");
    return failures;
}

static int32_t test_noon_sun_is_due_south_all_year(void) {
    int32_t failures = 0;
    int32_t days_not_south = 0;
    for (int32_t day = 1; day <= YEAR_DAYS; day++) {
        Vec3 noon = sun_direction(day, NOON_S, SITE_LATITUDE_RAD);
        days_not_south += !(noon.y < 0.0f && fabs((double)noon.x) <= UNIT_LENGTH_TOLERANCE);
    }
    CHECK(days_not_south == 0, "at 35 N the noon sun is never north of the zenith");
    return failures;
}

/* With the sun's centre on a horizon without air this would be 04:49 at 61 deg. Refraction and
 * the disc's radius make the day 10 minutes longer, as the published 14:30:51 shows. */
static int32_t test_sunrise_on_the_june_solstice(void) {
    int32_t failures = 0;
    double sunrise = sunrise_s(JUNE_SOLSTICE_DAY, SITE_LATITUDE_RAD);
    double sunset = sunset_s(JUNE_SOLSTICE_DAY, SITE_LATITUDE_RAD);
    double published_sunrise_s = 4.0 * HOUR_S + 44.0 * MINUTE_S + 35.0; /* noon - 14:30:51 / 2 */
    CHECK(near(sunrise, published_sunrise_s, TIME_TOLERANCE_S), "sunrise at 04:45");
    CHECK(near(azimuth_deg(JUNE_SOLSTICE_DAY, sunrise), 60.3, ANGLE_TOLERANCE_DEG),
          "sunrise 60.3 deg east of north");
    CHECK(near(azimuth_deg(JUNE_SOLSTICE_DAY, sunset), 360.0 - 60.3, ANGLE_TOLERANCE_DEG),
          "sunset 60.3 deg west of north");
    return failures;
}

static int32_t test_sun_is_at_the_horizon_altitude_at_rise_and_set(void) {
    int32_t failures = 0;
    double worst_deg = 0.0;
    int32_t days_out_of_order = 0;
    for (int32_t day = 1; day <= YEAR_DAYS; day++) {
        double sunrise = sunrise_s(day, SITE_LATITUDE_RAD),
               sunset = sunset_s(day, SITE_LATITUDE_RAD);
        double at_rise = (double)sun_altitude_rad(day, sunrise, SITE_LATITUDE_RAD);
        double at_set = (double)sun_altitude_rad(day, sunset, SITE_LATITUDE_RAD);
        worst_deg = fmax(worst_deg, fabs(degrees(at_rise - SUN_HORIZON_ALTITUDE_RAD)));
        worst_deg = fmax(worst_deg, fabs(degrees(at_set - SUN_HORIZON_ALTITUDE_RAD)));
        days_out_of_order += !(sunrise < NOON_S && NOON_S < sunset);
    }
    CHECK(worst_deg <= 0.001, "altitude is -50 arcminutes at every sunrise and sunset");
    CHECK(days_out_of_order == 0, "sunrise is before noon and sunset after it");
    return failures;
}

static int32_t test_equinox_day_is_twelve_hours_and_rises_due_east(void) {
    int32_t failures = 0;
    double sunrise = sunrise_s(MARCH_EQUINOX_DAY, SITE_LATITUDE_RAD);
    CHECK(near(sun_day_length_s(MARCH_EQUINOX_DAY, SITE_LATITUDE_RAD), 12.0 * HOUR_S,
               10.0 * MINUTE_S),
          "12 hours within 10 minutes");
    CHECK(near(azimuth_deg(MARCH_EQUINOX_DAY, sunrise), 90.0, AZIMUTH_TOLERANCE_DEG),
          "sunrise due east");
    return failures;
}

static int32_t test_day_length_follows_the_seasons(void) {
    int32_t failures = 0;
    int32_t days_against_the_season = 0;
    for (int32_t day = 1; day < YEAR_DAYS; day++) {
        double change_s =
            sun_day_length_s(day + 1, SITE_LATITUDE_RAD) - sun_day_length_s(day, SITE_LATITUDE_RAD);
        bool lengthening = day < JUNE_SOLSTICE_DAY || day >= DECEMBER_SOLSTICE_DAY;
        days_against_the_season += lengthening ? change_s < 0.0 : change_s > 0.0;
    }
    CHECK(days_against_the_season == 0, "days grow from 21 December to 21 June, then shrink");
    CHECK(near(sun_day_length_s(JUNE_SOLSTICE_DAY, SITE_LATITUDE_RAD),
               14.0 * HOUR_S + 31.0 * MINUTE_S, TIME_TOLERANCE_S),
          "longest day 14 h 31 min");
    CHECK(near(sun_day_length_s(DECEMBER_SOLSTICE_DAY, SITE_LATITUDE_RAD),
               9.0 * HOUR_S + 48.0 * MINUTE_S, TIME_TOLERANCE_S),
          "shortest day 9 h 48 min");
    return failures;
}

static int32_t test_matches_published_days_for_kyoto(void) {
    int32_t failures = 0;
    for (int32_t i = 0; i < KYOTO_2026_DAYS; i++) {
        const PublishedDay *day = &KYOTO_2026[i];
        int32_t n = day->day_of_year;
        double sunrise = sunrise_s(n, SITE_LATITUDE_RAD), sunset = sunset_s(n, SITE_LATITUDE_RAD);
        CHECK(near(sunset - sunrise, day->day_length_s, TIME_TOLERANCE_S), day->date);
        CHECK(near(noon_altitude_deg(n), day->noon_altitude_deg, ANGLE_TOLERANCE_DEG), day->date);
        CHECK(near(azimuth_deg(n, sunrise), day->sunrise_azimuth_deg, AZIMUTH_TOLERANCE_DEG),
              day->date);
        CHECK(near(azimuth_deg(n, sunset), day->sunset_azimuth_deg, AZIMUTH_TOLERANCE_DEG),
              day->date);
    }
    return failures;
}

static int32_t test_polar_day_and_night_have_no_crossing(void) {
    int32_t failures = 0;
    CHECK(sun_day_length_s(JUNE_SOLSTICE_DAY, ARCTIC_LATITUDE_RAD) == DAY_S,
          "midnight sun at 80 N in June: the day is 24 hours");
    CHECK(sun_day_length_s(DECEMBER_SOLSTICE_DAY, ARCTIC_LATITUDE_RAD) == 0.0,
          "polar night at 80 N in December: the day is 0 hours");
    CHECK(sunrise_s(DECEMBER_SOLSTICE_DAY, ARCTIC_LATITUDE_RAD) == NOON_S,
          "with no sunrise the answer is noon, not NaN");
    return failures;
}

static int32_t test_table_shows_the_solstice_day(void) {
    int32_t failures = 0;
    char *text = NULL;
    size_t size = 0;
    FILE *out = open_memstream(&text, &size);
    CHECK(out != NULL, "open_memstream");
    if (out) {
        sun_table_print(out, JUNE_SOLSTICE_DAY, SITE_LATITUDE_RAD);
        fclose(out);
        CHECK(strstr(text, "sunrise     04:44:38  azimuth  60.3 deg NE") != NULL, "sunrise line");
        CHECK(strstr(text, "day length  14:30:43") != NULL, "day length line");
        CHECK(strstr(text, "00:00   -31.6      0.0 N      sun down") != NULL, "midnight row");
        CHECK(strstr(text, "12:00   +78.4    180.0 S        0.41 m toward   0.0 deg N") != NULL,
              "noon row: the post's shadow is 0.41 m long and points north");
        free(text);
    }
    return failures;
}

int32_t test_sun_run(void) {
    return test_celestial_pole_stands_at_the_latitude() +
           test_celestial_equator_rises_east_and_sets_west() + test_azimuth_is_a_compass_bearing() +
           test_june_solstice_is_at_noon_on_day_172() +
           test_equinoxes_fall_on_their_calendar_days() +
           test_time_carries_across_midnight_and_new_year() + test_solstice_noon_altitudes() +
           test_post_shadows_at_solstice_noons() + test_direction_is_unit_length() +
           test_altitude_is_symmetric_about_noon() + test_noon_sun_is_due_south_all_year() +
           test_sunrise_on_the_june_solstice() +
           test_sun_is_at_the_horizon_altitude_at_rise_and_set() +
           test_equinox_day_is_twelve_hours_and_rises_due_east() +
           test_day_length_follows_the_seasons() + test_matches_published_days_for_kyoto() +
           test_polar_day_and_night_have_no_crossing() + test_table_shows_the_solstice_day();
}
