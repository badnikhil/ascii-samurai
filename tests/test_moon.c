/* The moon ephemeris (src/moon.c) against published constants and what follows from them, and
 * against the sun module: the moon is placed from the sun, so the two must agree. */
#include <math.h>
#include <stdbool.h>

#include "celestial.h"
#include "check.h"
#include "moon.h"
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
#define MOON_FARTHEST_OFF_ECLIPTIC_DEG 5.2 /* its orbit is tilted by 5.145 */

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

TEST(calendar_day_counts_from_the_first_midnight) {
    CHECK_NEAR(moon_calendar_day(1, 1, 0.0), 0.0, 0.0);
    CHECK_NEAR(moon_calendar_day(1, 172, 21600.0), 171.25, 0.0);
    CHECK_NEAR(moon_calendar_day(2, 1, 0.0), 365.0, 0.0);
}

TEST(direction_is_unit_length) {
    int32_t samples_off = 0; /* counted so that a NaN is off too */
    for (int32_t sample = 0; sample < 500; sample++) {
        const Vec3 moon = moon_direction(NEW_MOON_DAY + sample * 0.37, SITE_LATITUDE_RAD);
        const float length = sqrtf(moon.x * moon.x + moon.y * moon.y + moon.z * moon.z);
        samples_off += !(fabsf(length - 1.0f) < 1e-6f);
    }
    CHECK_INT(samples_off, 0);
}

TEST(first_quarters_are_a_synodic_month_apart) {
    const double first = waxing_half_moon_day(NEW_MOON_DAY + 3.0, NEW_MOON_DAY + 12.0);
    const double second = waxing_half_moon_day(NEW_MOON_DAY + 33.0, NEW_MOON_DAY + 42.0);
    CHECK_NEAR(second - first, 29.53, 0.01);
}

TEST(lit_fraction_at_new_quarter_full) {
    const double tolerance = 0.001;
    CHECK_NEAR(lit_fraction_at(NEW_MOON_DAY), 0.0, tolerance);
    CHECK_NEAR(lit_fraction_at(FIRST_QUARTER_DAY), 0.5, tolerance);
    CHECK_NEAR(lit_fraction_at(FULL_MOON_DAY), 1.0, tolerance);
    CHECK_NEAR(lit_fraction_at(LAST_QUARTER_DAY), 0.5, tolerance);
}

TEST(phase_angle_is_positive_waxing_negative_waning) {
    CHECK(moon_phase_angle_rad(FIRST_QUARTER_DAY) > 0.0f);
    CHECK(moon_phase_angle_rad(LAST_QUARTER_DAY) < 0.0f);
}

TEST(new_moon_is_at_the_sun) {
    const Vec3 moon = moon_direction(NEW_MOON_DAY, SITE_LATITUDE_RAD); /* on its node */
    CHECK_NEAR(angle_between_deg(moon, sun_at(NEW_MOON_DAY)), 0.0, SAME_SKY_TOLERANCE_DEG);
}

TEST(full_moon_is_opposite_the_sun) {
    for (int32_t month = 0; month < 13; month++) {
        const double day = FULL_MOON_DAY + month * MOON_SYNODIC_MONTH_DAYS;
        const Vec3 sun = sun_at(day);
        const Vec3 opposite = { -sun.x, -sun.y, -sun.z };
        CHECK_NEAR(angle_between_deg(moon_direction(day, SITE_LATITUDE_RAD), opposite), 0.0,
                   MOON_FARTHEST_OFF_ECLIPTIC_DEG);
    }
}

TEST(phase_angle_matches_the_directions) {
    const int32_t samples = 200;
    const double step_days = 365.0 / samples; /* a year: the sun's speed varies through it */
    for (int32_t sample = 0; sample < samples; sample++) {
        const double day = NEW_MOON_DAY + sample * step_days;
        const double apart_deg =
            angle_between_deg(moon_direction(day, SITE_LATITUDE_RAD), sun_at(day));
        const double phase_deg = fabs((double)moon_phase_angle_rad(day)) / RAD_PER_DEG;
        CHECK_NEAR(phase_deg, 180.0 - apart_deg, SAME_SKY_TOLERANCE_DEG);
    }
}

/* At the instant of full moon the phase angle is the moon's distance from the ecliptic. */
static double full_moon_off_ecliptic_deg(int32_t month) {
    const double day = FULL_MOON_DAY + month * MOON_SYNODIC_MONTH_DAYS;
    return fabs((double)moon_phase_angle_rad(day)) / RAD_PER_DEG;
}

TEST(full_moons_stray_5_degrees_from_the_ecliptic) {
    double farthest_deg = 0.0;
    for (int32_t month = 0; month < 13; month++) {
        farthest_deg = fmax(farthest_deg, full_moon_off_ecliptic_deg(month));
    }
    CHECK(farthest_deg > 4.5);
    CHECK(farthest_deg < MOON_FARTHEST_OFF_ECLIPTIC_DEG);
}

/* 223 synodic months are 242 draconic months to within an hour, which is why eclipses repeat:
 * a full moon comes back to the same distance from the node. */
TEST(full_moons_repeat_after_a_saros) {
    const int32_t saros_months = 223;
    for (int32_t month = 0; month < 13; month++) {
        CHECK_NEAR(full_moon_off_ecliptic_deg(month + saros_months),
                   full_moon_off_ecliptic_deg(month), 0.1);
    }
}

/* A quarter of a draconic month after the node the moon is 5.1 degrees north of the ecliptic.
 * It is then at longitude 178, where the ecliptic itself is 0.7 degrees north of the equator
 * and crosses the meridian 55.7 degrees up at 35 N; the moon passes 4.7 degrees higher. */
TEST(moon_is_north_of_the_ecliptic_after_the_rising_node) {
    const double quarter_draconic_month_days = 6.8;
    const double culmination_deg =
        next_culmination_altitude_deg(NEW_MOON_DAY + quarter_draconic_month_days - 0.5);
    CHECK_NEAR(culmination_deg, 60.4, 1.0);
}

/* A lunar day (moonrise to moonrise) averages 24 h 50.5 min; counted per calendar day that is
 * 24 h of delay in one synodic month, 48.8 minutes a day. */
TEST(moonrise_is_49_minutes_later_per_day) {
    const double first_rise = moon_next_rise_day(NEW_MOON_DAY, SITE_LATITUDE_RAD);
    double rise = first_rise;
    int32_t moonrises = 0;
    while (rise - first_rise < MOON_SYNODIC_MONTH_DAYS - 0.5) {
        rise = moon_next_rise_day(rise, SITE_LATITUDE_RAD);
        moonrises++;
    }
    const double elapsed_days = rise - first_rise;
    const double lag_min_per_day = (elapsed_days - moonrises) / elapsed_days * MINUTES_PER_DAY;
    CHECK_INT(moonrises, 29);
    CHECK_NEAR(lag_min_per_day, 48.8, 2.0);
}

TEST(new_moon_rises_and_sets_with_the_sun) {
    const double midnight = midnight_before(NEW_MOON_DAY_OF_YEAR);
    const double sunrise_h = sunrise_s(NEW_MOON_DAY_OF_YEAR, SITE_LATITUDE_RAD) / HOUR_S;
    const double sunset_h = sunset_s(NEW_MOON_DAY_OF_YEAR, SITE_LATITUDE_RAD) / HOUR_S;
    const double rise_h = hour_of_day(moon_next_rise_day(midnight, SITE_LATITUDE_RAD));
    const double set_h = hour_of_day(moon_next_set_day(midnight, SITE_LATITUDE_RAD));
    CHECK_NEAR(clock_gap_h(rise_h, sunrise_h), 0.0, 0.5);
    CHECK_NEAR(clock_gap_h(set_h, sunset_h), 0.0, 1.0);
}

TEST(first_quarter_is_highest_at_sunset_and_sets_at_midnight) {
    const double midnight = midnight_before(FIRST_QUARTER_DAY_OF_YEAR);
    const double sunset_h = sunset_s(FIRST_QUARTER_DAY_OF_YEAR, SITE_LATITUDE_RAD) / HOUR_S;
    const double highest_h = hour_of_day(moon_next_culmination_day(midnight, SITE_LATITUDE_RAD));
    const double set_h = hour_of_day(moon_next_set_day(midnight + 0.5, SITE_LATITUDE_RAD));
    CHECK_NEAR(clock_gap_h(highest_h, sunset_h), 0.0, 1.5);
    CHECK_NEAR(clock_gap_h(set_h, 0.0), 0.0, 1.0);
}

TEST(full_moon_rises_at_sunset_and_is_highest_at_midnight) {
    const double noon = midnight_before(FULL_MOON_DAY_OF_YEAR) + 0.5;
    const double sunset_h = sunset_s(FULL_MOON_DAY_OF_YEAR, SITE_LATITUDE_RAD) / HOUR_S;
    const double rise_h = hour_of_day(moon_next_rise_day(noon, SITE_LATITUDE_RAD));
    const double highest_h = hour_of_day(moon_next_culmination_day(noon, SITE_LATITUDE_RAD));
    CHECK_NEAR(clock_gap_h(rise_h, sunset_h), 0.0, 0.5);
    CHECK_NEAR(clock_gap_h(highest_h, 0.0), 0.0, 1.0);
}

/* On the meridian a full moon stands where the sun stands half a year away: 90 - latitude -/+
 * the obliquity, give or take the 5.2 degrees of the moon's own latitude. */
TEST(full_moon_is_low_in_summer_and_high_in_winter) {
    const double summer_deg = next_culmination_altitude_deg(FULL_MOON_DAY - 0.5);
    const double winter_deg = next_culmination_altitude_deg(WINTER_FULL_MOON_DAY - 0.5);
    const double equator_deg =
        90.0 - SITE_LATITUDE_DEG; /* where the equator crosses the meridian */
    CHECK_NEAR(summer_deg, equator_deg - OBLIQUITY_DEG, MOON_FARTHEST_OFF_ECLIPTIC_DEG);
    CHECK_NEAR(winter_deg, equator_deg + OBLIQUITY_DEG, MOON_FARTHEST_OFF_ECLIPTIC_DEG);
}

TEST(rise_and_set_are_horizon_crossings) {
    const double minute = 1.0 / MINUTES_PER_DAY;
    const double rise = moon_next_rise_day(FULL_MOON_DAY, SITE_LATITUDE_RAD);
    const double set = moon_next_set_day(FULL_MOON_DAY, SITE_LATITUDE_RAD);
    CHECK(rise > FULL_MOON_DAY);
    CHECK(set > FULL_MOON_DAY);
    CHECK(moon_direction(rise - minute, SITE_LATITUDE_RAD).z < 0.0f); /* up through the horizon */
    CHECK(moon_direction(rise + minute, SITE_LATITUDE_RAD).z > 0.0f);
    CHECK(moon_direction(set - minute, SITE_LATITUDE_RAD).z > 0.0f); /* and down through it */
    CHECK(moon_direction(set + minute, SITE_LATITUDE_RAD).z < 0.0f);
}

TEST(culmination_is_the_highest_point_due_south) {
    const double quarter_hour = 0.25 / HOURS_PER_DAY;
    const double culmination = moon_next_culmination_day(FULL_MOON_DAY, SITE_LATITUDE_RAD);
    const Vec3 moon = moon_direction(culmination, SITE_LATITUDE_RAD);
    CHECK(culmination > FULL_MOON_DAY);
    CHECK_NEAR(moon.x, 0.0, 1e-6);
    CHECK(moon.y < 0.0f);
    CHECK(moon.z > 0.0f);
    CHECK(altitude_deg_at(culmination) > altitude_deg_at(culmination - quarter_hour));
    CHECK(altitude_deg_at(culmination) > altitude_deg_at(culmination + quarter_hour));
}

TEST(no_rise_or_set_near_the_pole) {
    const double near_pole_rad = 89.0 * RAD_PER_DEG;
    CHECK(moon_direction(NEW_MOON_DAY, near_pole_rad).z > 0.0f); /* the June new moon is up there */
    CHECK(isnan(moon_next_set_day(NEW_MOON_DAY, near_pole_rad)));
}

TEST(bright_limb_faces_the_sun) {
    const double tolerance_rad = 1e-4;
    const Vec3 moon_south = { 0.0f, -0.8f, 0.6f };
    const Vec3 sun_under_moon = { 0.0f, -1.0f, 0.0f };
    const Vec3 sun_over_moon = { 0.0f, 0.0f, 1.0f };
    const Vec3 sun_west = { -1.0f, 0.0f, 0.0f }; /* to the right of someone facing south */
    const Vec3 sun_east = { 1.0f, 0.0f, 0.0f };
    CHECK_NEAR(moon_bright_limb_angle_rad(moon_south, sun_over_moon), 0.0, tolerance_rad);
    CHECK_NEAR(fabsf(moon_bright_limb_angle_rad(moon_south, sun_under_moon)), PI, tolerance_rad);
    CHECK_NEAR(moon_bright_limb_angle_rad(moon_south, sun_west), -0.5 * PI, tolerance_rad);
    CHECK_NEAR(moon_bright_limb_angle_rad(moon_south, sun_east), 0.5 * PI, tolerance_rad);
    CHECK_NEAR(moon_bright_limb_angle_rad(moon_south, moon_south), 0.0, 0.0); /* sun behind it */
}

TEST(evening_crescent_is_lit_from_below_right) {
    const double three_days_old_evening = NEW_MOON_DAY + 3.0 + 20.0 / HOURS_PER_DAY;
    const Vec3 moon = moon_direction(three_days_old_evening, SITE_LATITUDE_RAD);
    const float limb_rad = moon_bright_limb_angle_rad(moon, sun_at(three_days_old_evening));
    CHECK(moon.z > 0.0f); /* up in the west at 20:00 */
    CHECK(moon.x < 0.0f);
    CHECK(limb_rad > -(float)PI);
    CHECK(limb_rad < -(float)(0.5 * PI));
}

/* 0.32 lux is the most a full moon can give (overhead, at perigee: Kyba, Mohar and Posch 2017);
 * at the moon's mean distance, 1.16 times less light, that is 0.27 lux. */
TEST(full_moon_overhead_gives_a_quarter_lux) {
    const float lux = moon_illuminance_lux(0.0f, (float)(0.5 * PI));
    CHECK_REL(lux, 0.27, 0.15);
}

/* The same paper's typical figure: 0.05 to 0.1 lux at temperate latitudes in summer, where the
 * full moon culminates 20 to 25 degrees up. */
TEST(low_summer_full_moon_gives_a_twentieth_to_a_tenth_lux) {
    for (int32_t altitude_deg = 20; altitude_deg <= 25; altitude_deg += 5) {
        const float altitude_rad = (float)(altitude_deg * RAD_PER_DEG);
        const float level_lux = moon_illuminance_lux(0.0f, altitude_rad) * sinf(altitude_rad);
        CHECK(level_lux > 0.05f);
        CHECK(level_lux < 0.1f);
    }
}

TEST(quarter_moon_gives_a_tenth_of_full_moon_light) {
    const float altitude_rad = 1.0f;
    const float ratio = moon_illuminance_lux((float)(0.5 * PI), altitude_rad) /
                        moon_illuminance_lux(0.0f, altitude_rad);
    CHECK_NEAR(ratio, 0.09, 0.02);
    CHECK_NEAR(moon_illuminance_lux((float)(-0.5 * PI), altitude_rad),
               moon_illuminance_lux((float)(0.5 * PI), altitude_rad), 0.0); /* waning = waxing */
}

/* Air masses crossed at an altitude, read back from the dimming against the zenith (1 air mass)
 * at the clear-sky loss of 0.21 per air mass. */
static double air_masses_at(float altitude_rad) {
    const float dimming =
        moon_illuminance_lux(0.0f, altitude_rad) / moon_illuminance_lux(0.0f, (float)(0.5 * PI));
    return 1.0 - log((double)dimming) / 0.21;
}

TEST(moonlight_crosses_2_air_masses_at_30_degrees_and_38_at_the_horizon) {
    const float just_up_rad = 1e-4f;
    CHECK_NEAR(air_masses_at((float)(30.0 * RAD_PER_DEG)), 2.0, 0.02);
    CHECK_NEAR(air_masses_at(just_up_rad), 38.0, 0.5);
}

TEST(moonlight_grows_with_altitude_and_stops_at_the_horizon) {
    bool grows = true;
    float lower_lux = moon_illuminance_lux(0.0f, 0.001f);
    for (int32_t altitude_deg = 1; altitude_deg <= 90; altitude_deg++) {
        const float lux = moon_illuminance_lux(0.0f, (float)(altitude_deg * RAD_PER_DEG));
        grows = grows && lux > lower_lux;
        lower_lux = lux;
    }
    CHECK(grows);
    CHECK(moon_illuminance_lux(0.0f, 0.001f) > 0.0f); /* just up */
    CHECK_NEAR(moon_illuminance_lux(0.0f, 0.0f), 0.0, 0.0);
    CHECK_NEAR(moon_illuminance_lux(0.0f, -0.3f), 0.0, 0.0);
}
