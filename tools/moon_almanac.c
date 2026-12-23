/* moon_almanac: a month of the moon over the game's site, one line per day, to check the moon
 * module by eye before anything draws the sky. `make moon-almanac`. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "moon.h"

#define PI 3.14159265358979323846
#define RAD_PER_DEG (PI / 180.0)
#define MINUTES_PER_DAY 1440
#define MINUTES_PER_HOUR 60

#define ALMANAC_LATITUDE_RAD (35.0 * RAD_PER_DEG)
#define YEAR 1
#define FIRST_DAY_OF_YEAR 172 /* the new moon the calendar starts on */
#define DAYS_LISTED 31

static void print_day(int32_t day_of_year);
static void print_culmination(double midnight);
static const char *phase_name(float phase_angle_rad);
static double culmination_in_day(double midnight);
static void print_clock(double midnight, double event_day);

int main(void) {
    puts("Moon at 35 N, year 1. Light is on level ground under a clear sky when the moon is "
         "highest.");
    puts("day  phase            lit    rise   set    highest  altitude  light");
    for (int32_t day = 0; day < DAYS_LISTED; day++) {
        print_day(FIRST_DAY_OF_YEAR + day);
    }
    return 0;
}

static void print_day(int32_t day_of_year) {
    const double midnight = moon_calendar_day(YEAR, day_of_year, 0.0);
    const float noon_phase_rad = moon_phase_angle_rad(midnight + 0.5);
    printf("%3d  %-15s  %3.0f %%  ", day_of_year, phase_name(noon_phase_rad),
           100.0 * (double)moon_illuminated_fraction(noon_phase_rad));
    print_clock(midnight, moon_next_rise_day(midnight, ALMANAC_LATITUDE_RAD));
    print_clock(midnight, moon_next_set_day(midnight, ALMANAC_LATITUDE_RAD));
    print_culmination(midnight);
}

static void print_culmination(double midnight) {
    const double highest_day = culmination_in_day(midnight);
    print_clock(midnight, highest_day);
    if (isnan(highest_day)) {
        puts("  --        --");
        return;
    }
    const float sin_altitude = moon_direction(highest_day, ALMANAC_LATITUDE_RAD).z;
    const float altitude_rad = asinf(sin_altitude);
    const float level_lux =
        moon_illuminance_lux(moon_phase_angle_rad(highest_day), altitude_rad) * sin_altitude;
    printf("  %4.1f deg  %.4f lux\n", (double)altitude_rad / RAD_PER_DEG, (double)level_lux);
}

static const char *phase_name(float phase_angle_rad) {
    static const char *const NAMES[] = { "new",           "waxing crescent",
                                         "first quarter", "waxing gibbous",
                                         "full",          "waning gibbous",
                                         "last quarter",  "waning crescent" };
    const double eighth_turn_deg = 45.0;
    const double phase_deg = (double)phase_angle_rad / RAD_PER_DEG;
    const double ahead_of_sun_deg = 180.0 - phase_deg; /* 0 new .. 180 full .. 360 new */
    return NAMES[(int32_t)floor(ahead_of_sun_deg / eighth_turn_deg + 0.5) % 8];
}

/* The minute of this day at which the moon stops climbing; NAN on the one day a month it does
 * not. */
static double culmination_in_day(double midnight) {
    const double minute = 1.0 / MINUTES_PER_DAY;
    for (int32_t m = 0; m < MINUTES_PER_DAY; m++) {
        const double day = midnight + m * minute;
        const float height = moon_direction(day, ALMANAC_LATITUDE_RAD).z;
        if (height > moon_direction(day - minute, ALMANAC_LATITUDE_RAD).z &&
            height >= moon_direction(day + minute, ALMANAC_LATITUDE_RAD).z) {
            return day;
        }
    }
    return NAN;
}

/* Prints hh:mm for an event inside the day that starts at midnight, dashes for any other. */
static void print_clock(double midnight, double event_day) {
    const double minutes_in = floor((event_day - midnight) * MINUTES_PER_DAY + 0.5);
    if (!(minutes_in >= 0.0 && minutes_in < MINUTES_PER_DAY)) {
        printf("--:--  ");
        return;
    }
    const int32_t minute = (int32_t)minutes_in;
    printf("%02d:%02d  ", minute / MINUTES_PER_HOUR, minute % MINUTES_PER_HOUR);
}
