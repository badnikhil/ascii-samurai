#include "selftest.h"

#include <math.h>

#include "check.h"
#include "clock.h"

#define STEPS_PER_DAY_AT_DEFAULT_SCALE (24 * 60 * SIM_HZ) /* 24 real minutes: 86 400 steps */
#define STEPS_TO_FIRST_MIDNIGHT 64800                     /* 06:00 to 24:00 in calendar seconds */
#define LAST_SECOND_OF_DAY_S (CLOCK_DAY_S - 1.0)
#define MINUTE_PER_STEP_TIME_SCALE 3600.0f
#define MINUTES_PER_YEAR (CLOCK_DAYS_PER_YEAR * 24 * 60)
#define YEAR_S (CLOCK_DAYS_PER_YEAR * CLOCK_DAY_S)
#define SEASONS_PER_YEAR 4
#define CALENDAR_DAY_EPS 1e-12
#define REAL_TIME_SCALE 1.0f
#define REAL_TIME_STEPS_PER_DAY (86400 * SIM_HZ)
#define REAL_TIME_DAY_TOLERANCE_S 1e-5 /* measured drift over one day of 1/60 s steps: 1.4e-6 s */

static int32_t test_clock_starts_at_six_on_the_solstice(void);
static int32_t test_default_scale_steps_one_calendar_second(void);
static int32_t test_midnight_falls_on_the_exact_step(void);
static int32_t test_a_day_takes_86400_steps_at_default_scale(void);
static int32_t test_last_second_of_the_day_carries_into_the_next_day(void);
static int32_t test_last_second_of_the_year_carries_into_the_next_year(void);
static int32_t test_a_year_of_minute_steps_returns_to_the_same_date(void);
static int32_t test_real_time_scale_keeps_a_day_within_microseconds(void);
static int32_t test_seasons_begin_on_the_equinox_and_solstice_dates(void);
static int32_t test_a_year_passes_through_four_seasons_in_order(void);
static int32_t test_winter_and_the_calendar_step_carry_across_the_new_year(void);
static int32_t test_zero_time_scale_freezes_the_calendar(void);
static int32_t test_time_scale_is_clamped_to_its_range(void);
static int32_t test_set_calendar_carries_backward_across_the_year(void);
static int32_t test_set_calendar_keeps_day_s_inside_the_day(void);
static int32_t test_set_calendar_carries_years_in_one_call(void);
static int32_t test_set_calendar_ignores_times_beyond_its_range(void);
static int32_t test_calendar_day_counts_from_day_1_of_year_1(void);
static int32_t test_calendar_day_runs_on_across_the_new_year_and_a_jump(void);
static int32_t test_hour_stays_below_24(void);
static int32_t test_time_of_day_splits_hours_minutes_seconds(void);
static int32_t test_clock_hash_sees_every_field(void);
static void step_n(SimClock *clock, int32_t steps);
static int32_t day_of_year_of(int32_t month, int32_t day_of_month);

int32_t test_clock_run(void) {
    return test_clock_starts_at_six_on_the_solstice() +
           test_default_scale_steps_one_calendar_second() +
           test_midnight_falls_on_the_exact_step() +
           test_a_day_takes_86400_steps_at_default_scale() +
           test_last_second_of_the_day_carries_into_the_next_day() +
           test_last_second_of_the_year_carries_into_the_next_year() +
           test_a_year_of_minute_steps_returns_to_the_same_date() +
           test_real_time_scale_keeps_a_day_within_microseconds() +
           test_seasons_begin_on_the_equinox_and_solstice_dates() +
           test_a_year_passes_through_four_seasons_in_order() +
           test_winter_and_the_calendar_step_carry_across_the_new_year() +
           test_zero_time_scale_freezes_the_calendar() + test_time_scale_is_clamped_to_its_range() +
           test_set_calendar_carries_backward_across_the_year() +
           test_set_calendar_keeps_day_s_inside_the_day() +
           test_set_calendar_carries_years_in_one_call() +
           test_set_calendar_ignores_times_beyond_its_range() +
           test_calendar_day_counts_from_day_1_of_year_1() +
           test_calendar_day_runs_on_across_the_new_year_and_a_jump() + test_hour_stays_below_24() +
           test_time_of_day_splits_hours_minutes_seconds() + test_clock_hash_sees_every_field();
}

static int32_t test_clock_starts_at_six_on_the_solstice(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    CHECK(clock.step == 0, "a new clock is at step 0");
    CHECK(clock.day_of_year == 172 && clock.year == 1, "a new clock is on day 172 of year 1");
    CHECK(clock_hour(&clock) == 6.0f, "a new clock reads 06:00");
    CHECK(clock_season(&clock) == SEASON_SUMMER, "a new clock is on the first day of summer");
    CHECK(clock.time_scale == 60.0f, "the default time scale is 60");
    return failures;
}

static int32_t test_default_scale_steps_one_calendar_second(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    CHECK(clock_calendar_dt_s(&clock) == 1.0f, "calendar dt at scale 60 is exactly 1 s");
    clock_step(&clock);
    CHECK(clock.step == 1, "a step counts once");
    CHECK(clock.day_s == CLOCK_START_DAY_S + 1.0, "a step at scale 60 adds exactly 1 s");
    return failures;
}

static int32_t test_midnight_falls_on_the_exact_step(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    step_n(&clock, STEPS_TO_FIRST_MIDNIGHT - 1);
    CHECK(clock.day_of_year == CLOCK_START_DAY_OF_YEAR && clock.day_s == LAST_SECOND_OF_DAY_S,
          "one step before midnight it is still 23:59:59 of the same day");
    clock_step(&clock);
    CHECK(clock.day_of_year == CLOCK_START_DAY_OF_YEAR + 1 && clock.day_s == 0.0,
          "the next step is exactly 00:00:00 of the next day");
    return failures;
}

static int32_t test_a_day_takes_86400_steps_at_default_scale(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    step_n(&clock, STEPS_PER_DAY_AT_DEFAULT_SCALE);
    CHECK(clock.step == 86400, "24 real minutes are 86 400 steps");
    CHECK(clock.day_of_year == CLOCK_START_DAY_OF_YEAR + 1, "and one calendar day");
    CHECK(clock.day_s == CLOCK_START_DAY_S, "and the time of day is the same, to the bit");
    return failures;
}

static int32_t test_last_second_of_the_day_carries_into_the_next_day(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, 10, LAST_SECOND_OF_DAY_S);
    clock_step(&clock);
    CHECK(clock.day_of_year == 11 && clock.day_s == 0.0 && clock.year == CLOCK_START_YEAR,
          "23:59:59 + 1 s is 00:00:00 of the next day");
    return failures;
}

static int32_t test_last_second_of_the_year_carries_into_the_next_year(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, CLOCK_DAYS_PER_YEAR, LAST_SECOND_OF_DAY_S);
    clock_step(&clock);
    CHECK(clock.day_of_year == 1 && clock.year == CLOCK_START_YEAR + 1 && clock.day_s == 0.0,
          "the last second of day 365 carries into day 1 of the next year");
    return failures;
}

static int32_t test_a_year_of_minute_steps_returns_to_the_same_date(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_time_scale(&clock, MINUTE_PER_STEP_TIME_SCALE);
    double calendar_s = 0;
    for (int32_t i = 0; i < MINUTES_PER_YEAR; i++) {
        calendar_s += (double)clock_calendar_dt_s(&clock);
        clock_step(&clock);
    }
    CHECK(clock.year == CLOCK_START_YEAR + 1 && clock.day_of_year == CLOCK_START_DAY_OF_YEAR,
          "365 days of one-minute steps land on the same day of the next year");
    CHECK(clock.day_s == CLOCK_START_DAY_S, "at the same time of day, to the bit");
    CHECK(calendar_s == YEAR_S, "and the calendar dt handed to the systems adds up to that year");
    return failures;
}

/* 1/60 s has no exact binary form, so this scale is the one that rounds */
static int32_t test_real_time_scale_keeps_a_day_within_microseconds(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_time_scale(&clock, REAL_TIME_SCALE);
    step_n(&clock, REAL_TIME_STEPS_PER_DAY);
    double seconds_gained = (clock.day_of_year - CLOCK_START_DAY_OF_YEAR - 1) * CLOCK_DAY_S +
                            clock.day_s - CLOCK_START_DAY_S;
    CHECK(fabs(seconds_gained) < REAL_TIME_DAY_TOLERANCE_S,
          "a day of 1/60 s steps ends within 10 microseconds of a day");
    return failures;
}

static int32_t test_seasons_begin_on_the_equinox_and_solstice_dates(void) {
    int32_t failures = 0;
    const int32_t first_day[SEASONS_PER_YEAR] = { CLOCK_SPRING_FIRST_DAY, CLOCK_SUMMER_FIRST_DAY,
                                                  CLOCK_AUTUMN_FIRST_DAY, CLOCK_WINTER_FIRST_DAY };
    const int32_t month[SEASONS_PER_YEAR] = { 3, 6, 9, 12 },
                  day[SEASONS_PER_YEAR] = { 20, 21, 23, 21 };
    const Season begins[SEASONS_PER_YEAR] = { SEASON_SPRING, SEASON_SUMMER, SEASON_AUTUMN,
                                              SEASON_WINTER };
    const Season ends[SEASONS_PER_YEAR] = { SEASON_WINTER, SEASON_SPRING, SEASON_SUMMER,
                                            SEASON_AUTUMN };
    SimClock clock;
    clock_init(&clock);
    for (int32_t k = 0; k < SEASONS_PER_YEAR; k++) {
        CHECK(first_day[k] == day_of_year_of(month[k], day[k]),
              "seasons begin on 20 March, 21 June, 23 September and 21 December");
        clock_set_calendar(&clock, first_day[k], 0);
        CHECK(clock_season(&clock) == begins[k], "the season has begun at 00:00 of its first day");
        clock_set_calendar(&clock, first_day[k] - 1, LAST_SECOND_OF_DAY_S);
        CHECK(clock_season(&clock) == ends[k], "and not a second earlier");
    }
    return failures;
}

static int32_t test_a_year_passes_through_four_seasons_in_order(void) {
    int32_t failures = 0;
    const Season order_from_start[SEASONS_PER_YEAR] = { SEASON_SUMMER, SEASON_AUTUMN, SEASON_WINTER,
                                                        SEASON_SPRING };
    int32_t days_in[SEASON_COUNT] = { 0 }, changes = 0;
    bool in_order = true;
    SimClock clock;
    clock_init(&clock);
    clock_set_time_scale(&clock, CLOCK_TIME_SCALE_MAX); /* one day per step */
    for (int32_t day = 0; day < CLOCK_DAYS_PER_YEAR; day++) {
        Season today = clock_season(&clock);
        days_in[today]++;
        clock_step(&clock);
        if (clock_season(&clock) != today) {
            changes++;
            in_order = in_order && clock_season(&clock) == order_from_start[changes % 4];
        }
    }
    CHECK(changes == SEASONS_PER_YEAR && in_order,
          "from the start: summer, autumn, winter, spring and summer again");
    CHECK(clock.year == CLOCK_START_YEAR + 1 && clock_season(&clock) == SEASON_SUMMER,
          "365 days later it is the first day of summer of the next year");
    CHECK(days_in[SEASON_SPRING] == 93 && days_in[SEASON_SUMMER] == 94 &&
              days_in[SEASON_AUTUMN] == 89 && days_in[SEASON_WINTER] == 89,
          "spring, summer, autumn and winter last 93, 94, 89 and 89 days");
    return failures;
}

static int32_t test_winter_and_the_calendar_step_carry_across_the_new_year(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, CLOCK_DAYS_PER_YEAR, LAST_SECOND_OF_DAY_S);
    Season before = clock_season(&clock);
    float dt_before_s = clock_calendar_dt_s(&clock);
    clock_step(&clock);
    CHECK(clock.year == CLOCK_START_YEAR + 1 && clock.day_of_year == 1, "the year has turned");
    CHECK(before == SEASON_WINTER && clock_season(&clock) == SEASON_WINTER,
          "it is winter on both sides of the new year");
    CHECK(dt_before_s == 1.0f && clock_calendar_dt_s(&clock) == 1.0f,
          "and a step is one calendar second on both sides");
    return failures;
}

static int32_t test_zero_time_scale_freezes_the_calendar(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_time_scale(&clock, 0);
    step_n(&clock, SIM_HZ);
    CHECK(clock.step == SIM_HZ, "steps still count at time scale 0");
    CHECK(clock.day_s == CLOCK_START_DAY_S && clock_calendar_dt_s(&clock) == 0.0f,
          "the calendar stands still at time scale 0");
    return failures;
}

static int32_t test_time_scale_is_clamped_to_its_range(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_time_scale(&clock, -5.0f);
    CHECK(clock.time_scale == 0, "a negative time scale becomes 0");
    clock_set_time_scale(&clock, NAN);
    CHECK(clock.time_scale == 0, "a NaN time scale becomes 0");
    clock_set_time_scale(&clock, INFINITY);
    CHECK(clock.time_scale == CLOCK_TIME_SCALE_MAX, "an infinite time scale becomes the maximum");
    clock_step(&clock);
    CHECK(clock.day_of_year == CLOCK_START_DAY_OF_YEAR + 1 && clock.day_s == CLOCK_START_DAY_S,
          "the maximum time scale is one day per step");
    return failures;
}

static int32_t test_set_calendar_carries_backward_across_the_year(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, 1, -CLOCK_HOUR_S);
    CHECK(clock.year == CLOCK_START_YEAR - 1 && clock.day_of_year == CLOCK_DAYS_PER_YEAR,
          "an hour before midnight of day 1 is day 365 of the year before");
    CHECK(clock_hour(&clock) == 23.0f, "at 23:00");
    return failures;
}

static int32_t test_set_calendar_keeps_day_s_inside_the_day(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, 50, -1e-20); /* -1e-20 + 86400 rounds to 86400 exactly */
    CHECK(clock.day_s >= 0 && clock.day_s < CLOCK_DAY_S, "day_s stays in [0, one day)");
    CHECK(clock.day_of_year == 50 && clock.day_s == 0.0, "a vanishing step back is midnight");
    clock_set_calendar(&clock, 50, nextafter(0, -1)); /* divided by a day it is -0 */
    CHECK(clock.day_of_year == 50 && clock.day_s == 0.0, "so is the smallest step back there is");
    clock_set_calendar(&clock, 50, 2 * CLOCK_DAY_S + 5.0);
    CHECK(clock.day_of_year == 52 && clock.day_s == 5.0, "two days and 5 s carry two days");
    return failures;
}

static int32_t test_set_calendar_carries_years_in_one_call(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, CLOCK_START_DAY_OF_YEAR, 10 * YEAR_S + 5.0);
    CHECK(clock.year == CLOCK_START_YEAR + 10 && clock.day_of_year == CLOCK_START_DAY_OF_YEAR &&
              clock.day_s == 5.0,
          "ten years and 5 s of seconds are ten years on, 00:00:05 of the same day");
    clock_set_calendar(&clock, CLOCK_START_DAY_OF_YEAR, -3 * YEAR_S + CLOCK_START_DAY_S);
    CHECK(clock.year == CLOCK_START_YEAR + 7 && clock.day_of_year == CLOCK_START_DAY_OF_YEAR &&
              clock.day_s == CLOCK_START_DAY_S,
          "three years of seconds back are three years back");
    clock_set_calendar(&clock, 3 * CLOCK_DAYS_PER_YEAR + 10, 0);
    CHECK(clock.year == CLOCK_START_YEAR + 10 && clock.day_of_year == 10,
          "day 1105 is day 10 three years on");
    clock_set_calendar(&clock, 1 - CLOCK_DAYS_PER_YEAR, 0);
    CHECK(clock.year == CLOCK_START_YEAR + 9 && clock.day_of_year == 1,
          "365 days before day 1 is day 1 of the year before");
    return failures;
}

/* each of these would hang or overflow a clock that carried them */
static int32_t test_set_calendar_ignores_times_beyond_its_range(void) {
    int32_t failures = 0;
    const double beyond[] = { 1e300, -1e300, 2 * CLOCK_SET_MAX_S, (double)INFINITY, (double)NAN };
    SimClock clock;
    clock_init(&clock);
    uint32_t start = clock_hash(&clock);
    for (int32_t i = 0; i < (int32_t)(sizeof beyond / sizeof beyond[0]); i++) {
        clock_set_calendar(&clock, 1, beyond[i]);
        CHECK(clock_hash(&clock) == start,
              "a time beyond the settable range leaves the clock alone");
    }
    clock_set_calendar(&clock, 1, CLOCK_SET_MAX_S);
    CHECK(clock.year == CLOCK_START_YEAR + 1000 && clock.day_of_year == 1 && clock.day_s == 0.0,
          "the limit itself is 1000 years on, to the second");
    return failures;
}

static int32_t test_calendar_day_counts_from_day_1_of_year_1(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    CHECK(clock_calendar_day(&clock) == 171.25,
          "the start, 06:00 on day 172, is calendar day 171.25");
    clock_set_calendar(&clock, 1, 0);
    CHECK(clock_calendar_day(&clock) == 0.0, "00:00 on day 1 of year 1 is calendar day 0");
    return failures;
}

static int32_t test_calendar_day_runs_on_across_the_new_year_and_a_jump(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, CLOCK_DAYS_PER_YEAR, LAST_SECOND_OF_DAY_S);
    double before = clock_calendar_day(&clock);
    clock_step(&clock);
    CHECK(clock_calendar_day(&clock) == 365.0, "the first instant of year 2 is calendar day 365");
    CHECK(fabs(clock_calendar_day(&clock) - before - 1.0 / CLOCK_DAY_S) < CALENDAR_DAY_EPS,
          "one second after the last second of year 1");
    clock_set_calendar(&clock, clock.day_of_year, clock.day_s + 36 * CLOCK_HOUR_S);
    CHECK(clock_calendar_day(&clock) == 366.5, "a jump of 36 hours moves it a day and a half");
    return failures;
}

static int32_t test_hour_stays_below_24(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, 1, nextafter(CLOCK_DAY_S, 0));
    CHECK(clock_hour(&clock) < 24.0f, "the instant before midnight is still below 24 h");
    clock_set_calendar(&clock, 1, 0);
    CHECK(clock_hour(&clock) == 0.0f, "midnight is 0 h");
    clock_set_calendar(&clock, 1, 13.5 * CLOCK_HOUR_S);
    CHECK(clock_hour(&clock) == 13.5f, "13:30 is 13.5 h");
    return failures;
}

static int32_t test_time_of_day_splits_hours_minutes_seconds(void) {
    int32_t failures = 0;
    SimClock clock;
    clock_init(&clock);
    ClockTime start = clock_time_of_day(&clock);
    CHECK(start.hour == 6 && start.minute == 0 && start.second == 0, "the start is 06:00:00");
    step_n(&clock, 3661);
    ClockTime later = clock_time_of_day(&clock);
    CHECK(later.hour == 7 && later.minute == 1 && later.second == 1, "3661 s later is 07:01:01");
    clock_set_calendar(&clock, 1, nextafter(CLOCK_DAY_S, 0));
    ClockTime last = clock_time_of_day(&clock);
    CHECK(last.hour == 23 && last.minute == 59 && last.second == 59, "the day ends at 23:59:59");
    return failures;
}

static int32_t test_clock_hash_sees_every_field(void) {
    int32_t failures = 0;
    SimClock base, changed;
    clock_init(&base);
    changed = base;
    CHECK(clock_hash(&base) == clock_hash(&changed), "equal clocks hash equal");
    changed.step++;
    CHECK(clock_hash(&base) != clock_hash(&changed), "the hash sees the step");
    changed = base;
    changed.day_s = nextafter(base.day_s, 0);
    CHECK(clock_hash(&base) != clock_hash(&changed), "the hash sees one bit of the time of day");
    changed = base;
    changed.day_of_year++;
    CHECK(clock_hash(&base) != clock_hash(&changed), "the hash sees the day");
    changed = base;
    changed.year++;
    CHECK(clock_hash(&base) != clock_hash(&changed), "the hash sees the year");
    changed = base;
    changed.time_scale = 1.0f;
    CHECK(clock_hash(&base) != clock_hash(&changed), "the hash sees the time scale");
    return failures;
}

static void step_n(SimClock *clock, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        clock_step(clock);
    }
}

/* in the 365-day year: 1 January is day 1 */
static int32_t day_of_year_of(int32_t month, int32_t day_of_month) {
    static const int32_t DAYS_IN_MONTH[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int32_t day = day_of_month;
    for (int32_t m = 1; m < month; m++) {
        day += DAYS_IN_MONTH[m - 1];
    }
    return day;
}
