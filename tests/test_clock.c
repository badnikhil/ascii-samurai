#include "check.h"

#include <math.h>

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

static SimClock new_clock(void);
static SimClock clock_at(int32_t day_of_year, double day_s);
static void step_n(SimClock *clock, int32_t steps);
static void check_date(const SimClock *clock, int32_t year, int32_t day_of_year);
static int32_t day_of_year_of(int32_t month, int32_t day_of_month);

TEST(clock_starts_at_six_on_the_solstice) {
    SimClock clock = new_clock();
    CHECK_INT(clock.step, 0);
    check_date(&clock, 1, 172);
    CHECK_NEAR(clock_hour(&clock), 6.0, 0.0);
    CHECK_INT(clock_season(&clock), SEASON_SUMMER);
    CHECK_NEAR(clock.time_scale, 60.0, 0.0);
}

TEST(default_scale_steps_one_calendar_second) {
    SimClock clock = new_clock();
    CHECK_NEAR(clock_calendar_dt_s(&clock), 1.0, 0.0);
    clock_step(&clock);
    CHECK_INT(clock.step, 1);
    CHECK_NEAR(clock.day_s, CLOCK_START_DAY_S + 1.0, 0.0);
}

TEST(midnight_falls_on_the_exact_step) {
    SimClock clock = new_clock();
    step_n(&clock, STEPS_TO_FIRST_MIDNIGHT - 1);
    CHECK_INT(clock.day_of_year, CLOCK_START_DAY_OF_YEAR);
    CHECK_NEAR(clock.day_s, LAST_SECOND_OF_DAY_S, 0.0);
    clock_step(&clock);
    CHECK_INT(clock.day_of_year, CLOCK_START_DAY_OF_YEAR + 1);
    CHECK_NEAR(clock.day_s, 0.0, 0.0);
}

TEST(day_takes_86400_steps_at_default_scale) {
    SimClock clock = new_clock();
    step_n(&clock, STEPS_PER_DAY_AT_DEFAULT_SCALE);
    CHECK_INT(clock.step, 86400);
    CHECK_INT(clock.day_of_year, CLOCK_START_DAY_OF_YEAR + 1);
    CHECK_NEAR(clock.day_s, CLOCK_START_DAY_S, 0.0); /* to the bit */
}

TEST(last_second_of_the_day_carries_into_the_next_day) {
    SimClock clock = clock_at(10, LAST_SECOND_OF_DAY_S);
    clock_step(&clock);
    check_date(&clock, CLOCK_START_YEAR, 11);
    CHECK_NEAR(clock.day_s, 0.0, 0.0);
}

TEST(last_second_of_the_year_carries_into_the_next_year) {
    SimClock clock = clock_at(CLOCK_DAYS_PER_YEAR, LAST_SECOND_OF_DAY_S);
    clock_step(&clock);
    check_date(&clock, CLOCK_START_YEAR + 1, 1);
    CHECK_NEAR(clock.day_s, 0.0, 0.0);
}

TEST(year_of_minute_steps_returns_to_the_same_date) {
    SimClock clock = new_clock();
    clock_set_time_scale(&clock, MINUTE_PER_STEP_TIME_SCALE);
    double calendar_s = 0;
    for (int32_t i = 0; i < MINUTES_PER_YEAR; i++) {
        calendar_s += (double)clock_calendar_dt_s(&clock);
        clock_step(&clock);
    }
    check_date(&clock, CLOCK_START_YEAR + 1, CLOCK_START_DAY_OF_YEAR);
    CHECK_NEAR(clock.day_s, CLOCK_START_DAY_S, 0.0);
    CHECK_NEAR(calendar_s, YEAR_S, 0.0); /* what the systems were handed adds up to the year */
}

/* 1/60 s has no exact binary form, so this scale is the one that rounds */
TEST(real_time_scale_keeps_a_day_within_microseconds) {
    SimClock clock = new_clock();
    clock_set_time_scale(&clock, REAL_TIME_SCALE);
    step_n(&clock, REAL_TIME_STEPS_PER_DAY);
    double elapsed_s = (clock.day_of_year - CLOCK_START_DAY_OF_YEAR) * CLOCK_DAY_S + clock.day_s -
                       CLOCK_START_DAY_S;
    CHECK_NEAR(elapsed_s, CLOCK_DAY_S, REAL_TIME_DAY_TOLERANCE_S);
}

/* 20 March, 21 June, 23 September, 21 December: each has begun at 00:00, not a second earlier */
TEST(clock_date_is_the_month_and_the_day_of_the_day_of_the_year) {
    for (int32_t day = 1; day <= CLOCK_DAYS_PER_YEAR; day++) {
        SimClock clock = clock_at(day, 0);
        ClockDate date = clock_date(&clock);
        CHECK_INT(day_of_year_of(date.month, date.day), day);
    }
}

TEST(seasons_begin_on_the_equinox_and_solstice_dates) {
    const int32_t first_day[SEASONS_PER_YEAR] = { CLOCK_SPRING_FIRST_DAY, CLOCK_SUMMER_FIRST_DAY,
                                                  CLOCK_AUTUMN_FIRST_DAY, CLOCK_WINTER_FIRST_DAY };
    const int32_t month[SEASONS_PER_YEAR] = { 3, 6, 9, 12 };
    const int32_t day[SEASONS_PER_YEAR] = { 20, 21, 23, 21 };
    const Season begins[SEASONS_PER_YEAR] = { SEASON_SPRING, SEASON_SUMMER, SEASON_AUTUMN,
                                              SEASON_WINTER };
    const Season ends[SEASONS_PER_YEAR] = { SEASON_WINTER, SEASON_SPRING, SEASON_SUMMER,
                                            SEASON_AUTUMN };
    for (int32_t k = 0; k < SEASONS_PER_YEAR; k++) {
        CHECK_INT(first_day[k], day_of_year_of(month[k], day[k]));
        SimClock first_instant = clock_at(first_day[k], 0);
        CHECK_INT(clock_season(&first_instant), begins[k]);
        SimClock second_before = clock_at(first_day[k] - 1, LAST_SECOND_OF_DAY_S);
        CHECK_INT(clock_season(&second_before), ends[k]);
    }
}

TEST(year_passes_through_four_seasons_in_order) {
    const Season order_from_start[SEASONS_PER_YEAR] = { SEASON_SUMMER, SEASON_AUTUMN, SEASON_WINTER,
                                                        SEASON_SPRING };
    int32_t days_in[SEASON_COUNT] = { 0 }, changes = 0, out_of_order = 0;
    SimClock clock = new_clock();
    clock_set_time_scale(&clock, CLOCK_TIME_SCALE_MAX); /* one day per step */
    for (int32_t day = 0; day < CLOCK_DAYS_PER_YEAR; day++) {
        Season today = clock_season(&clock);
        days_in[today]++;
        clock_step(&clock);
        if (clock_season(&clock) != today) {
            changes++;
            out_of_order += clock_season(&clock) != order_from_start[changes % SEASONS_PER_YEAR];
        }
    }
    CHECK_INT(changes, SEASONS_PER_YEAR);
    CHECK_INT(out_of_order, 0);
    CHECK_INT(clock.year, CLOCK_START_YEAR + 1);
    CHECK_INT(clock_season(&clock), SEASON_SUMMER);
    CHECK_INT(days_in[SEASON_SPRING], 93);
    CHECK_INT(days_in[SEASON_SUMMER], 94);
    CHECK_INT(days_in[SEASON_AUTUMN], 89);
    CHECK_INT(days_in[SEASON_WINTER], 89);
}

TEST(winter_and_the_calendar_step_carry_across_the_new_year) {
    SimClock clock = clock_at(CLOCK_DAYS_PER_YEAR, LAST_SECOND_OF_DAY_S);
    CHECK_INT(clock_season(&clock), SEASON_WINTER);
    CHECK_NEAR(clock_calendar_dt_s(&clock), 1.0, 0.0);
    clock_step(&clock);
    check_date(&clock, CLOCK_START_YEAR + 1, 1);
    CHECK_INT(clock_season(&clock), SEASON_WINTER);
    CHECK_NEAR(clock_calendar_dt_s(&clock), 1.0, 0.0);
}

TEST(zero_time_scale_freezes_the_calendar_and_still_counts_steps) {
    SimClock clock = new_clock();
    clock_set_time_scale(&clock, 0);
    step_n(&clock, SIM_HZ);
    CHECK_INT(clock.step, SIM_HZ);
    CHECK_NEAR(clock.day_s, CLOCK_START_DAY_S, 0.0);
    CHECK_NEAR(clock_calendar_dt_s(&clock), 0.0, 0.0);
}

TEST(time_scale_is_clamped_to_its_range) {
    SimClock clock = new_clock();
    clock_set_time_scale(&clock, -5.0f);
    CHECK_NEAR(clock.time_scale, 0.0, 0.0);
    clock_set_time_scale(&clock, REAL_TIME_SCALE);
    clock_set_time_scale(&clock, NAN);
    CHECK_NEAR(clock.time_scale, 0.0, 0.0);
    clock_set_time_scale(&clock, INFINITY);
    CHECK_NEAR(clock.time_scale, CLOCK_TIME_SCALE_MAX, 0.0);
}

TEST(maximum_time_scale_is_one_day_per_step) {
    SimClock clock = new_clock();
    clock_set_time_scale(&clock, CLOCK_TIME_SCALE_MAX);
    clock_step(&clock);
    CHECK_INT(clock.day_of_year, CLOCK_START_DAY_OF_YEAR + 1);
    CHECK_NEAR(clock.day_s, CLOCK_START_DAY_S, 0.0);
}

TEST(set_calendar_carries_backward_across_the_year) {
    SimClock clock = clock_at(1, -CLOCK_HOUR_S);
    check_date(&clock, CLOCK_START_YEAR - 1, CLOCK_DAYS_PER_YEAR);
    CHECK_NEAR(clock_hour(&clock), 23.0, 0.0);
}

TEST(set_calendar_keeps_day_s_inside_the_day) {
    /* the first plus a day rounds to a whole day; the second divided by a day is -0 */
    const double vanishing_step_back_s[] = { -1e-20, nextafter(0, -1) };
    for (int32_t i = 0; i < 2; i++) {
        SimClock midnight = clock_at(50, vanishing_step_back_s[i]);
        CHECK_INT(midnight.day_of_year, 50);
        CHECK_NEAR(midnight.day_s, 0.0, 0.0);
    }
    SimClock two_days_on = clock_at(50, 2 * CLOCK_DAY_S + 5.0);
    CHECK_INT(two_days_on.day_of_year, 52);
    CHECK_NEAR(two_days_on.day_s, 5.0, 0.0);
}

TEST(set_calendar_carries_years_of_seconds) {
    SimClock clock = clock_at(CLOCK_START_DAY_OF_YEAR, 10 * YEAR_S + 5.0);
    check_date(&clock, CLOCK_START_YEAR + 10, CLOCK_START_DAY_OF_YEAR);
    CHECK_NEAR(clock.day_s, 5.0, 0.0);
    clock_set_calendar(&clock, CLOCK_START_DAY_OF_YEAR, -3 * YEAR_S + CLOCK_START_DAY_S);
    check_date(&clock, CLOCK_START_YEAR + 7, CLOCK_START_DAY_OF_YEAR);
    CHECK_NEAR(clock.day_s, CLOCK_START_DAY_S, 0.0);
}

TEST(set_calendar_carries_years_of_days) {
    SimClock clock = clock_at(3 * CLOCK_DAYS_PER_YEAR + 10, 0);
    check_date(&clock, CLOCK_START_YEAR + 3, 10);
    clock_set_calendar(&clock, 1 - CLOCK_DAYS_PER_YEAR, 0);
    check_date(&clock, CLOCK_START_YEAR + 2, 1);
}

/* each of these would hang or overflow a clock that carried them */
TEST(set_calendar_ignores_times_beyond_its_range) {
    const double beyond_s[] = { 1e300, -1e300, 2 * CLOCK_SET_MAX_S, (double)INFINITY, (double)NAN };
    SimClock clock = new_clock();
    uint32_t start = clock_hash(&clock);
    for (int32_t i = 0; i < (int32_t)(sizeof beyond_s / sizeof beyond_s[0]); i++) {
        clock_set_calendar(&clock, 1, beyond_s[i]);
        CHECK_INT(clock_hash(&clock), start);
    }
}

TEST(set_calendar_reaches_exactly_1000_years) {
    SimClock clock = clock_at(1, CLOCK_SET_MAX_S);
    check_date(&clock, CLOCK_START_YEAR + 1000, 1);
    CHECK_NEAR(clock.day_s, 0.0, 0.0);
}

TEST(calendar_day_counts_from_day_1_of_year_1) {
    SimClock clock = new_clock();
    CHECK_NEAR(clock_calendar_day(&clock), 171.25, 0.0); /* 06:00 on day 172 */
    clock_set_calendar(&clock, 1, 0);
    CHECK_NEAR(clock_calendar_day(&clock), 0.0, 0.0);
}

TEST(calendar_day_runs_on_across_the_new_year_and_a_jump) {
    SimClock clock = clock_at(CLOCK_DAYS_PER_YEAR, LAST_SECOND_OF_DAY_S);
    CHECK_NEAR(clock_calendar_day(&clock), 365.0 - 1.0 / CLOCK_DAY_S, CALENDAR_DAY_EPS);
    clock_step(&clock);
    CHECK_NEAR(clock_calendar_day(&clock), 365.0, 0.0);
    clock_set_calendar(&clock, clock.day_of_year, clock.day_s + 36 * CLOCK_HOUR_S);
    CHECK_NEAR(clock_calendar_day(&clock), 366.5, 0.0);
}

TEST(hour_stays_below_24) {
    SimClock clock = clock_at(1, nextafter(CLOCK_DAY_S, 0));
    CHECK(clock_hour(&clock) < 24.0f);
    clock_set_calendar(&clock, 1, 0);
    CHECK_NEAR(clock_hour(&clock), 0.0, 0.0);
    clock_set_calendar(&clock, 1, 13.5 * CLOCK_HOUR_S);
    CHECK_NEAR(clock_hour(&clock), 13.5, 0.0);
}

TEST(time_of_day_splits_hours_minutes_seconds) {
    SimClock clock = new_clock();
    step_n(&clock, 3661);
    ClockTime later = clock_time_of_day(&clock);
    CHECK_INT(later.hour, 7);
    CHECK_INT(later.minute, 1);
    CHECK_INT(later.second, 1);
    clock_set_calendar(&clock, 1, nextafter(CLOCK_DAY_S, 0));
    ClockTime last = clock_time_of_day(&clock);
    CHECK_INT(last.hour, 23);
    CHECK_INT(last.minute, 59);
    CHECK_INT(last.second, 59);
}

TEST(time_of_day_is_six_o_clock_at_the_start) {
    SimClock clock = new_clock();
    ClockTime start = clock_time_of_day(&clock);
    CHECK_INT(start.hour, 6);
    CHECK_INT(start.minute, 0);
    CHECK_INT(start.second, 0);
}

TEST(clock_hash_sees_every_field) {
    const SimClock base = new_clock();
    SimClock changed = base;
    CHECK_INT(clock_hash(&changed), clock_hash(&base));
    changed.step++;
    CHECK(clock_hash(&changed) != clock_hash(&base));
    changed = base;
    changed.day_s = nextafter(base.day_s, 0);
    CHECK(clock_hash(&changed) != clock_hash(&base));
    changed = base;
    changed.day_of_year++;
    CHECK(clock_hash(&changed) != clock_hash(&base));
    changed = base;
    changed.year++;
    CHECK(clock_hash(&changed) != clock_hash(&base));
    changed = base;
    changed.time_scale = 1.0f;
    CHECK(clock_hash(&changed) != clock_hash(&base));
}

static SimClock new_clock(void) {
    SimClock clock;
    clock_init(&clock);
    return clock;
}

static SimClock clock_at(int32_t day_of_year, double day_s) {
    SimClock clock = new_clock();
    clock_set_calendar(&clock, day_of_year, day_s);
    return clock;
}

static void step_n(SimClock *clock, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        clock_step(clock);
    }
}

static void check_date(const SimClock *clock, int32_t year, int32_t day_of_year) {
    CHECK_INT(clock->year, year);
    CHECK_INT(clock->day_of_year, day_of_year);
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
