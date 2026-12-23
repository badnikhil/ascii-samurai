/* The moon ephemeris (src/moon.c) against published constants and what follows from them, and
 * against the sun module: the moon is placed from the sun, so the two must agree. */
#include <math.h>
#include <stdbool.h>

#include "celestial.h"
#include "check.h"
#include "moon.h"
#include "selftest.h"
#include "sun.h"

#define PI (CELESTIAL_TAU / 2.0)
#define RAD_PER_DEG CELESTIAL_RAD_PER_DEG
#define DAY_S 86400.0
#define HOUR_S 3600.0
#define MINUTES_PER_DAY 1440.0
#define HOURS_PER_DAY 24.0

#define SITE_LATITUDE_DEG 35.0
#define OBLIQUITY_DEG 23.44

/* Calendar days (00:00 on day 1 of year 1 is 0). */
#define NEW_MOON_DAY 171.0 /* 00:00 on day 172 */
#define FIRST_QUARTER_DAY (NEW_MOON_DAY + 0.25 * MOON_SYNODIC_MONTH_DAYS)
#define FULL_MOON_DAY (NEW_MOON_DAY + 0.5 * MOON_SYNODIC_MONTH_DAYS)
#define LAST_QUARTER_DAY (NEW_MOON_DAY + 0.75 * MOON_SYNODIC_MONTH_DAYS)
#define WINTER_FULL_MOON_DAY (NEW_MOON_DAY + 6.5 * MOON_SYNODIC_MONTH_DAYS) /* day 364 */
#define NEW_MOON_DAY_OF_YEAR 172
#define FIRST_QUARTER_DAY_OF_YEAR 179 /* the quarter falls at 09:11 */
#define FULL_MOON_DAY_OF_YEAR 186     /* the moon is full at 18:22 */

/* Moon and sun come from one longitude through one transform, so their directions agree to the
 * rounding of a float vector. */
#define SAME_SKY_TOLERANCE_DEG 0.01

static int32_t test_calendar_day_counts_from_the_first_midnight(void);
static int32_t test_direction_is_unit_length(void);
static int32_t test_first_quarters_are_a_synodic_month_apart(void);
static int32_t test_lit_fraction_at_new_quarter_full(void);
static int32_t test_phase_angle_is_positive_waxing_negative_waning(void);
static int32_t test_new_moon_is_at_the_sun(void);
static int32_t test_full_moon_is_opposite_the_sun(void);
static int32_t test_phase_angle_matches_the_directions(void);
static int32_t test_full_moons_stray_5_degrees_from_the_ecliptic(void);
static int32_t test_full_moons_repeat_after_a_saros(void);
static int32_t test_moon_is_north_of_the_ecliptic_after_the_rising_node(void);
static int32_t test_moonrise_is_49_minutes_later_per_day(void);
static int32_t test_new_moon_rises_and_sets_with_the_sun(void);
static int32_t test_first_quarter_is_highest_at_sunset_and_sets_at_midnight(void);
static int32_t test_full_moon_rises_at_sunset_and_is_highest_at_midnight(void);
static int32_t test_full_moon_is_low_in_summer_and_high_in_winter(void);
static int32_t test_rise_and_set_are_horizon_crossings(void);
static int32_t test_culmination_is_the_highest_point_due_south(void);
static int32_t test_no_rise_or_set_near_the_pole(void);
static int32_t test_bright_limb_faces_the_sun(void);
static int32_t test_evening_crescent_is_lit_from_below_right(void);
static int32_t test_full_moon_overhead_gives_a_quarter_lux(void);
static int32_t test_low_summer_full_moon_gives_a_twentieth_to_a_tenth_lux(void);
static int32_t test_quarter_moon_gives_a_tenth_of_full_moon_light(void);
static int32_t test_moonlight_crosses_2_air_masses_at_30_degrees_and_38_at_the_horizon(void);
static int32_t test_moonlight_grows_with_altitude_and_stops_at_the_horizon(void);

int32_t test_moon_run(void) {
    return test_calendar_day_counts_from_the_first_midnight() + test_direction_is_unit_length() +
           test_first_quarters_are_a_synodic_month_apart() +
           test_lit_fraction_at_new_quarter_full() +
           test_phase_angle_is_positive_waxing_negative_waning() + test_new_moon_is_at_the_sun() +
           test_full_moon_is_opposite_the_sun() + test_phase_angle_matches_the_directions() +
           test_full_moons_stray_5_degrees_from_the_ecliptic() +
           test_full_moons_repeat_after_a_saros() +
           test_moon_is_north_of_the_ecliptic_after_the_rising_node() +
           test_moonrise_is_49_minutes_later_per_day() +
           test_new_moon_rises_and_sets_with_the_sun() +
           test_first_quarter_is_highest_at_sunset_and_sets_at_midnight() +
           test_full_moon_rises_at_sunset_and_is_highest_at_midnight() +
           test_full_moon_is_low_in_summer_and_high_in_winter() +
           test_rise_and_set_are_horizon_crossings() +
           test_culmination_is_the_highest_point_due_south() + test_no_rise_or_set_near_the_pole() +
           test_bright_limb_faces_the_sun() + test_evening_crescent_is_lit_from_below_right() +
           test_full_moon_overhead_gives_a_quarter_lux() +
           test_low_summer_full_moon_gives_a_twentieth_to_a_tenth_lux() +
           test_quarter_moon_gives_a_tenth_of_full_moon_light() +
           test_moonlight_crosses_2_air_masses_at_30_degrees_and_38_at_the_horizon() +
           test_moonlight_grows_with_altitude_and_stops_at_the_horizon();
}

/* The sun module's direction at a calendar instant (it carries seconds into days and years). */
static Vec3 sun_at(double calendar_day) {
    return sun_direction(1, calendar_day * DAY_S, SITE_LATITUDE_RAD);
}

/* From the cross and dot products: exact to float rounding at 0 and 180 degrees too. */
static double angle_between_deg(Vec3 a, Vec3 b) {
    const float cross_x = a.y * b.z - a.z * b.y;
    const float cross_y = a.z * b.x - a.x * b.z;
    const float cross_z = a.x * b.y - a.y * b.x;
    const float sine = sqrtf(cross_x * cross_x + cross_y * cross_y + cross_z * cross_z);
    const float cosine = a.x * b.x + a.y * b.y + a.z * b.z;
    return (double)atan2f(sine, cosine) / RAD_PER_DEG;
}

static double midnight_before(int32_t day_of_year) {
    return moon_calendar_day(1, day_of_year, 0.0);
}

static double hour_of_day(double calendar_day) {
    return (calendar_day - floor(calendar_day)) * HOURS_PER_DAY;
}

/* Hours between two times of day, the short way round the clock. */
static double clock_gap_h(double hour_a, double hour_b) {
    const double gap = fabs(hour_a - hour_b);
    return fmin(gap, HOURS_PER_DAY - gap);
}

static double altitude_deg_at(double calendar_day) {
    const Vec3 moon = moon_direction(calendar_day, SITE_LATITUDE_RAD);
    return (double)celestial_altitude_rad(moon) / RAD_PER_DEG;
}

/* The moon's altitude at its first culmination after from_day. */
static double next_culmination_altitude_deg(double from_day) {
    return altitude_deg_at(moon_next_culmination_day(from_day, SITE_LATITUDE_RAD));
}

static float lit_fraction_at(double calendar_day) {
    return moon_illuminated_fraction(moon_phase_angle_rad(calendar_day));
}

/* The instant inside [dark_day, bright_day] at which the waxing disc is half lit. */
static double waxing_half_moon_day(double dark_day, double bright_day) {
    for (int32_t halving = 0; halving < 40; halving++) {
        const double middle_day = 0.5 * (dark_day + bright_day);
        if (lit_fraction_at(middle_day) < 0.5f) {
            dark_day = middle_day;
        } else {
            bright_day = middle_day;
        }
    }
    return bright_day;
}

static int32_t test_calendar_day_counts_from_the_first_midnight(void) {
    int32_t failures = 0;
    CHECK(moon_calendar_day(1, 1, 0.0) == 0.0, "00:00 on day 1 of year 1 is day 0");
    CHECK(moon_calendar_day(1, 172, 21600.0) == 171.25, "06:00 on day 172 is day 171.25");
    CHECK(moon_calendar_day(2, 1, 0.0) == 365.0, "a year is 365 days");
    return failures;
}

static int32_t test_direction_is_unit_length(void) {
    int32_t failures = 0;
    float worst = 0.0f;
    for (int32_t sample = 0; sample < 500; sample++) {
        const Vec3 moon = moon_direction(NEW_MOON_DAY + sample * 0.37, SITE_LATITUDE_RAD);
        const float length = sqrtf(moon.x * moon.x + moon.y * moon.y + moon.z * moon.z);
        worst = fmaxf(worst, fabsf(length - 1.0f));
    }
    CHECK(worst < 1e-6f, "the moon's direction is a unit vector");
    return failures;
}

static int32_t test_first_quarters_are_a_synodic_month_apart(void) {
    int32_t failures = 0;
    const double first = waxing_half_moon_day(NEW_MOON_DAY + 3.0, NEW_MOON_DAY + 12.0);
    const double second = waxing_half_moon_day(NEW_MOON_DAY + 33.0, NEW_MOON_DAY + 42.0);
    CHECK(fabs((second - first) - 29.53) < 0.01, "first quarters are 29.53 days apart");
    return failures;
}

static int32_t test_lit_fraction_at_new_quarter_full(void) {
    int32_t failures = 0;
    const float tolerance = 0.001f;
    CHECK(lit_fraction_at(NEW_MOON_DAY) < tolerance, "a new moon is dark");
    CHECK(fabsf(lit_fraction_at(FIRST_QUARTER_DAY) - 0.5f) < tolerance, "first quarter: half");
    CHECK(fabsf(lit_fraction_at(FULL_MOON_DAY) - 1.0f) < tolerance, "a full moon is fully lit");
    CHECK(fabsf(lit_fraction_at(LAST_QUARTER_DAY) - 0.5f) < tolerance, "last quarter: half");
    return failures;
}

static int32_t test_phase_angle_is_positive_waxing_negative_waning(void) {
    int32_t failures = 0;
    CHECK(moon_phase_angle_rad(FIRST_QUARTER_DAY) > 0.0f, "waxing: positive phase angle");
    CHECK(moon_phase_angle_rad(LAST_QUARTER_DAY) < 0.0f, "waning: negative phase angle");
    return failures;
}

static int32_t test_new_moon_is_at_the_sun(void) {
    int32_t failures = 0;
    const Vec3 moon = moon_direction(NEW_MOON_DAY, SITE_LATITUDE_RAD);
    CHECK(angle_between_deg(moon, sun_at(NEW_MOON_DAY)) < SAME_SKY_TOLERANCE_DEG,
          "the new moon on its node stands exactly where the sun stands");
    return failures;
}

static int32_t test_full_moon_is_opposite_the_sun(void) {
    int32_t failures = 0;
    double worst_deg = 0.0;
    for (int32_t month = 0; month < 13; month++) {
        const double day = FULL_MOON_DAY + month * MOON_SYNODIC_MONTH_DAYS;
        const Vec3 sun = sun_at(day);
        const Vec3 opposite = { -sun.x, -sun.y, -sun.z };
        worst_deg =
            fmax(worst_deg, angle_between_deg(moon_direction(day, SITE_LATITUDE_RAD), opposite));
    }
    CHECK(worst_deg < 5.2, "every full moon of a year is opposite the sun, to its 5.1 degrees");
    return failures;
}

static int32_t test_phase_angle_matches_the_directions(void) {
    int32_t failures = 0;
    const int32_t samples = 200;
    const double step_days = 365.0 / samples; /* a year: the sun's speed varies through it */
    double worst_deg = 0.0;
    for (int32_t sample = 0; sample < samples; sample++) {
        const double day = NEW_MOON_DAY + sample * step_days;
        const double apart_deg =
            angle_between_deg(moon_direction(day, SITE_LATITUDE_RAD), sun_at(day));
        const double phase_deg = fabs((double)moon_phase_angle_rad(day)) / RAD_PER_DEG;
        worst_deg = fmax(worst_deg, fabs(phase_deg - (180.0 - apart_deg)));
    }
    CHECK(worst_deg < SAME_SKY_TOLERANCE_DEG,
          "phase angle = 180 degrees - the angle between moon and sun");
    return failures;
}

/* At the instant of full moon the phase angle is the moon's distance from the ecliptic. */
static double full_moon_off_ecliptic_deg(int32_t month) {
    const double day = FULL_MOON_DAY + month * MOON_SYNODIC_MONTH_DAYS;
    return fabs((double)moon_phase_angle_rad(day)) / RAD_PER_DEG;
}

static int32_t test_full_moons_stray_5_degrees_from_the_ecliptic(void) {
    int32_t failures = 0;
    double farthest_deg = 0.0;
    for (int32_t month = 0; month < 13; month++) {
        farthest_deg = fmax(farthest_deg, full_moon_off_ecliptic_deg(month));
    }
    CHECK(farthest_deg > 4.5 && farthest_deg < 5.2,
          "the farthest full moon of a year is 5 degrees off the ecliptic");
    return failures;
}

/* 223 synodic months are 242 draconic months to within an hour, which is why eclipses repeat:
 * a full moon comes back to the same distance from the node. */
static int32_t test_full_moons_repeat_after_a_saros(void) {
    int32_t failures = 0;
    const int32_t saros_months = 223;
    double worst_deg = 0.0;
    for (int32_t month = 0; month < 13; month++) {
        const double drift_deg =
            full_moon_off_ecliptic_deg(month) - full_moon_off_ecliptic_deg(month + saros_months);
        worst_deg = fmax(worst_deg, fabs(drift_deg));
    }
    CHECK(worst_deg < 0.1, "each full moon is as far off the ecliptic one saros later");
    return failures;
}

/* A quarter of a draconic month after the node the moon is 5.1 degrees north of the ecliptic.
 * It is then at longitude 178, where the ecliptic itself is 0.7 degrees north of the equator
 * and crosses the meridian 55.7 degrees up at 35 N; the moon passes 4.7 degrees higher. */
static int32_t test_moon_is_north_of_the_ecliptic_after_the_rising_node(void) {
    int32_t failures = 0;
    const double quarter_draconic_month_days = 6.8;
    const double culmination_deg =
        next_culmination_altitude_deg(NEW_MOON_DAY + quarter_draconic_month_days - 0.5);
    CHECK(fabs(culmination_deg - 60.4) < 1.0, "the moon culminates 4.7 degrees over the ecliptic");
    return failures;
}

/* A lunar day (moonrise to moonrise) averages 24 h 50.5 min; counted per calendar day that is
 * 24 h of delay in one synodic month, 48.8 minutes a day. */
static int32_t test_moonrise_is_49_minutes_later_per_day(void) {
    int32_t failures = 0;
    const double first_rise = moon_next_rise_day(NEW_MOON_DAY, SITE_LATITUDE_RAD);
    double rise = first_rise;
    int32_t moonrises = 0;
    while (rise - first_rise < MOON_SYNODIC_MONTH_DAYS - 0.5) {
        rise = moon_next_rise_day(rise, SITE_LATITUDE_RAD);
        moonrises++;
    }
    const double elapsed_days = rise - first_rise;
    const double lag_min_per_day = (elapsed_days - moonrises) / elapsed_days * MINUTES_PER_DAY;
    CHECK(moonrises == 29, "29 moonrises in a month of 30 days");
    CHECK(fabs(lag_min_per_day - 48.8) < 2.0, "moonrise is 48.8 minutes later per day");
    return failures;
}

static int32_t test_new_moon_rises_and_sets_with_the_sun(void) {
    int32_t failures = 0;
    const double midnight = midnight_before(NEW_MOON_DAY_OF_YEAR);
    const double sunrise_h = sunrise_s(NEW_MOON_DAY_OF_YEAR, SITE_LATITUDE_RAD) / HOUR_S;
    const double sunset_h = sunset_s(NEW_MOON_DAY_OF_YEAR, SITE_LATITUDE_RAD) / HOUR_S;
    const double rise_h = hour_of_day(moon_next_rise_day(midnight, SITE_LATITUDE_RAD));
    const double set_h = hour_of_day(moon_next_set_day(midnight, SITE_LATITUDE_RAD));
    CHECK(clock_gap_h(rise_h, sunrise_h) < 0.5, "new moon rises with the sun");
    CHECK(clock_gap_h(set_h, sunset_h) < 1.0, "new moon sets with the sun");
    return failures;
}

static int32_t test_first_quarter_is_highest_at_sunset_and_sets_at_midnight(void) {
    int32_t failures = 0;
    const double midnight = midnight_before(FIRST_QUARTER_DAY_OF_YEAR);
    const double sunset_h = sunset_s(FIRST_QUARTER_DAY_OF_YEAR, SITE_LATITUDE_RAD) / HOUR_S;
    const double highest_h = hour_of_day(moon_next_culmination_day(midnight, SITE_LATITUDE_RAD));
    const double set_h = hour_of_day(moon_next_set_day(midnight + 0.5, SITE_LATITUDE_RAD));
    CHECK(clock_gap_h(highest_h, sunset_h) < 1.5, "first quarter is highest near sunset");
    CHECK(clock_gap_h(set_h, 0.0) < 1.0, "first quarter sets near midnight");
    return failures;
}

static int32_t test_full_moon_rises_at_sunset_and_is_highest_at_midnight(void) {
    int32_t failures = 0;
    const double noon = midnight_before(FULL_MOON_DAY_OF_YEAR) + 0.5;
    const double sunset_h = sunset_s(FULL_MOON_DAY_OF_YEAR, SITE_LATITUDE_RAD) / HOUR_S;
    const double rise_h = hour_of_day(moon_next_rise_day(noon, SITE_LATITUDE_RAD));
    const double highest_h = hour_of_day(moon_next_culmination_day(noon, SITE_LATITUDE_RAD));
    CHECK(clock_gap_h(rise_h, sunset_h) < 0.5, "full moon rises at sunset");
    CHECK(clock_gap_h(highest_h, 0.0) < 1.0, "full moon is highest near midnight");
    return failures;
}

/* On the meridian a full moon stands where the sun stands half a year away: 90 - latitude -/+
 * the obliquity, give or take the 5.2 degrees of the moon's own latitude. */
static int32_t test_full_moon_is_low_in_summer_and_high_in_winter(void) {
    int32_t failures = 0;
    const double summer_deg = next_culmination_altitude_deg(FULL_MOON_DAY - 0.5);
    const double winter_deg = next_culmination_altitude_deg(WINTER_FULL_MOON_DAY - 0.5);
    const double equator_deg =
        90.0 - SITE_LATITUDE_DEG; /* where the equator crosses the meridian */
    CHECK(fabs(summer_deg - (equator_deg - OBLIQUITY_DEG)) < 5.2, "June full moon: 31.6 degrees");
    CHECK(fabs(winter_deg - (equator_deg + OBLIQUITY_DEG)) < 5.2, "December full moon: 78.4");
    return failures;
}

static int32_t test_rise_and_set_are_horizon_crossings(void) {
    int32_t failures = 0;
    const double minute = 1.0 / MINUTES_PER_DAY;
    const double rise = moon_next_rise_day(FULL_MOON_DAY, SITE_LATITUDE_RAD);
    const double set = moon_next_set_day(FULL_MOON_DAY, SITE_LATITUDE_RAD);
    CHECK(rise > FULL_MOON_DAY && set > FULL_MOON_DAY, "the next rise and set lie ahead");
    CHECK(moon_direction(rise - minute, SITE_LATITUDE_RAD).z < 0.0f &&
              moon_direction(rise + minute, SITE_LATITUDE_RAD).z > 0.0f,
          "the moon comes up through the horizon at moonrise");
    CHECK(moon_direction(set - minute, SITE_LATITUDE_RAD).z > 0.0f &&
              moon_direction(set + minute, SITE_LATITUDE_RAD).z < 0.0f,
          "the moon goes down through the horizon at moonset");
    return failures;
}

static int32_t test_culmination_is_the_highest_point_due_south(void) {
    int32_t failures = 0;
    const double quarter_hour = 0.25 / HOURS_PER_DAY;
    const double culmination = moon_next_culmination_day(FULL_MOON_DAY, SITE_LATITUDE_RAD);
    const Vec3 moon = moon_direction(culmination, SITE_LATITUDE_RAD);
    CHECK(culmination > FULL_MOON_DAY, "the next culmination lies ahead");
    CHECK(fabsf(moon.x) < 1e-6f && moon.y < 0.0f && moon.z > 0.0f, "the moon is up, due south");
    CHECK(altitude_deg_at(culmination) > altitude_deg_at(culmination - quarter_hour) &&
              altitude_deg_at(culmination) > altitude_deg_at(culmination + quarter_hour),
          "and higher than a quarter of an hour before or after");
    return failures;
}

static int32_t test_no_rise_or_set_near_the_pole(void) {
    int32_t failures = 0;
    const double near_pole_rad = 89.0 * RAD_PER_DEG;
    CHECK(moon_direction(NEW_MOON_DAY, near_pole_rad).z > 0.0f, "the June new moon is up there");
    CHECK(isnan(moon_next_set_day(NEW_MOON_DAY, near_pole_rad)), "and does not set within a day");
    return failures;
}

static int32_t test_bright_limb_faces_the_sun(void) {
    int32_t failures = 0;
    const float tolerance_rad = 1e-4f;
    const Vec3 moon_south = { 0.0f, -0.8f, 0.6f };
    const Vec3 sun_under_moon = { 0.0f, -1.0f, 0.0f };
    const Vec3 sun_over_moon = { 0.0f, 0.0f, 1.0f };
    const Vec3 sun_west = { -1.0f, 0.0f, 0.0f }; /* to the right of someone facing south */
    const Vec3 sun_east = { 1.0f, 0.0f, 0.0f };
    CHECK(fabsf(moon_bright_limb_angle_rad(moon_south, sun_over_moon)) < tolerance_rad,
          "sun above the moon: lit side up");
    CHECK(fabsf(fabsf(moon_bright_limb_angle_rad(moon_south, sun_under_moon)) - (float)PI) <
              tolerance_rad,
          "sun below the moon: lit side down");
    CHECK(fabsf(moon_bright_limb_angle_rad(moon_south, sun_west) + (float)(0.5 * PI)) <
              tolerance_rad,
          "sun to the right: lit side right");
    CHECK(fabsf(moon_bright_limb_angle_rad(moon_south, sun_east) - (float)(0.5 * PI)) <
              tolerance_rad,
          "sun to the left: lit side left");
    CHECK(moon_bright_limb_angle_rad(moon_south, moon_south) == 0.0f, "sun behind the moon: 0");
    return failures;
}

static int32_t test_evening_crescent_is_lit_from_below_right(void) {
    int32_t failures = 0;
    const double three_days_old_evening = NEW_MOON_DAY + 3.0 + 20.0 / HOURS_PER_DAY;
    const Vec3 moon = moon_direction(three_days_old_evening, SITE_LATITUDE_RAD);
    const float limb_rad = moon_bright_limb_angle_rad(moon, sun_at(three_days_old_evening));
    CHECK(moon.z > 0.0f && moon.x < 0.0f, "the young moon is up in the west at 20:00");
    CHECK(limb_rad > -(float)PI && limb_rad < -(float)(0.5 * PI),
          "its lit side faces down and to the right, after the set sun");
    return failures;
}

/* 0.32 lux is the most a full moon can give (overhead, at perigee: Kyba, Mohar and Posch 2017);
 * at the moon's mean distance, 1.16 times less light, that is 0.27 lux. */
static int32_t test_full_moon_overhead_gives_a_quarter_lux(void) {
    int32_t failures = 0;
    const float lux = moon_illuminance_lux(0.0f, (float)(0.5 * PI));
    CHECK(fabsf(lux - 0.27f) < 0.15f * 0.27f, "full moon at the zenith: 0.27 lux within 15 %");
    return failures;
}

/* The same paper's typical figure: 0.05 to 0.1 lux at temperate latitudes in summer, where the
 * full moon culminates 20 to 25 degrees up. */
static int32_t test_low_summer_full_moon_gives_a_twentieth_to_a_tenth_lux(void) {
    int32_t failures = 0;
    for (int32_t altitude_deg = 20; altitude_deg <= 25; altitude_deg += 5) {
        const float altitude_rad = (float)(altitude_deg * RAD_PER_DEG);
        const float level_lux = moon_illuminance_lux(0.0f, altitude_rad) * sinf(altitude_rad);
        CHECK(level_lux > 0.05f && level_lux < 0.1f,
              "low full moon: 0.05 to 0.1 lux on the ground");
    }
    return failures;
}

static int32_t test_quarter_moon_gives_a_tenth_of_full_moon_light(void) {
    int32_t failures = 0;
    const float altitude_rad = 1.0f;
    const float ratio = moon_illuminance_lux((float)(0.5 * PI), altitude_rad) /
                        moon_illuminance_lux(0.0f, altitude_rad);
    CHECK(fabsf(ratio - 0.09f) < 0.02f, "a half-lit moon gives 9 % of a full moon's light");
    CHECK(moon_illuminance_lux((float)(-0.5 * PI), altitude_rad) ==
              moon_illuminance_lux((float)(0.5 * PI), altitude_rad),
          "waxing and waning quarters are equally bright");
    return failures;
}

/* Air masses crossed at an altitude, read back from the dimming against the zenith (1 air mass)
 * at the clear-sky loss of 0.21 per air mass. */
static double air_masses_at(float altitude_rad) {
    const float dimming =
        moon_illuminance_lux(0.0f, altitude_rad) / moon_illuminance_lux(0.0f, (float)(0.5 * PI));
    return 1.0 - log((double)dimming) / 0.21;
}

static int32_t test_moonlight_crosses_2_air_masses_at_30_degrees_and_38_at_the_horizon(void) {
    int32_t failures = 0;
    const float just_up_rad = 1e-4f;
    CHECK(fabs(air_masses_at((float)(30.0 * RAD_PER_DEG)) - 2.0) < 0.02, "2 air masses at 30");
    CHECK(fabs(air_masses_at(just_up_rad) - 38.0) < 0.5, "38 air masses at the horizon");
    return failures;
}

static int32_t test_moonlight_grows_with_altitude_and_stops_at_the_horizon(void) {
    int32_t failures = 0;
    bool grows = true;
    float lower_lux = moon_illuminance_lux(0.0f, 0.001f);
    for (int32_t altitude_deg = 1; altitude_deg <= 90; altitude_deg++) {
        const float lux = moon_illuminance_lux(0.0f, (float)(altitude_deg * RAD_PER_DEG));
        grows = grows && lux > lower_lux;
        lower_lux = lux;
    }
    CHECK(grows, "a higher moon is brighter");
    CHECK(moon_illuminance_lux(0.0f, 0.001f) > 0.0f, "a moon just up gives some light");
    CHECK(moon_illuminance_lux(0.0f, 0.0f) == 0.0f && moon_illuminance_lux(0.0f, -0.3f) == 0.0f,
          "a moon on or under the horizon gives none");
    return failures;
}
