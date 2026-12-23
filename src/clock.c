#include "clock.h"

#include <math.h>

#include "fnv.h"

#define HOURS_PER_DAY 24.0f
#define SECONDS_PER_MINUTE 60
#define MINUTES_PER_HOUR 60

static double calendar_step_s(const SimClock *clock);
static void calendar_carry(SimClock *clock);

void clock_init(SimClock *clock) {
    *clock = (SimClock){
        .day_s = CLOCK_START_DAY_S,
        .day_of_year = CLOCK_START_DAY_OF_YEAR,
        .year = CLOCK_START_YEAR,
        .time_scale = CLOCK_TIME_SCALE_DEFAULT,
    };
}

void clock_step(SimClock *clock) {
    clock->step++;
    clock->day_s += calendar_step_s(clock);
    calendar_carry(clock);
}

void clock_set_calendar(SimClock *clock, int32_t day_of_year, double day_s) {
    clock->day_of_year = day_of_year;
    clock->day_s = day_s;
    calendar_carry(clock);
}

void clock_set_time_scale(SimClock *clock, float time_scale) {
    /* fmaxf returns its other operand for NaN, so NaN becomes 0 */
    clock->time_scale = fminf(fmaxf(time_scale, 0), CLOCK_TIME_SCALE_MAX);
}

float clock_calendar_dt_s(const SimClock *clock) {
    return (float)calendar_step_s(clock);
}

float clock_hour(const SimClock *clock) {
    float hour = (float)(clock->day_s / CLOCK_HOUR_S);
    /* the last 3 ms before midnight round up to 24 in a float */
    return hour < HOURS_PER_DAY ? hour : nextafterf(HOURS_PER_DAY, 0);
}

ClockTime clock_time_of_day(const SimClock *clock) {
    int32_t whole_s = (int32_t)clock->day_s;
    int32_t whole_minutes = whole_s / SECONDS_PER_MINUTE;
    return (ClockTime){
        .hour = whole_minutes / MINUTES_PER_HOUR,
        .minute = whole_minutes % MINUTES_PER_HOUR,
        .second = whole_s % SECONDS_PER_MINUTE,
    };
}

Season clock_season(const SimClock *clock) {
    int32_t day = clock->day_of_year;
    if (day < CLOCK_SPRING_FIRST_DAY || day >= CLOCK_WINTER_FIRST_DAY) {
        return SEASON_WINTER;
    }
    if (day < CLOCK_SUMMER_FIRST_DAY) {
        return SEASON_SPRING;
    }
    return day < CLOCK_AUTUMN_FIRST_DAY ? SEASON_SUMMER : SEASON_AUTUMN;
}

uint32_t clock_hash(const SimClock *clock) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &clock->step, sizeof clock->step);
    hash = fnv1a_bytes(hash, &clock->day_s, sizeof clock->day_s);
    hash = fnv1a_bytes(hash, &clock->day_of_year, sizeof clock->day_of_year);
    hash = fnv1a_bytes(hash, &clock->year, sizeof clock->year);
    return fnv1a_bytes(hash, &clock->time_scale, sizeof clock->time_scale);
}

/* time_scale / SIM_HZ in double, not SIM_DT_S * time_scale: the float 1/60 times 60 is
 * 1.00000005 s, which gains 4.5 ms per game day and rolls day 222 one step early. As a double
 * quotient every scale that is a multiple of SIM_HZ steps by a whole number of seconds, exactly. */
static double calendar_step_s(const SimClock *clock) {
    return (double)clock->time_scale / SIM_HZ;
}

/* Backward first: a tiny negative day_s plus a day rounds to exactly one day, and the forward
 * loop then carries it. One pass per day or year carried. */
static void calendar_carry(SimClock *clock) {
    while (clock->day_s < 0) {
        clock->day_s += CLOCK_DAY_S;
        clock->day_of_year--;
    }
    while (clock->day_s >= CLOCK_DAY_S) {
        clock->day_s -= CLOCK_DAY_S;
        clock->day_of_year++;
    }
    while (clock->day_of_year < 1) {
        clock->day_of_year += CLOCK_DAYS_PER_YEAR;
        clock->year--;
    }
    while (clock->day_of_year > CLOCK_DAYS_PER_YEAR) {
        clock->day_of_year -= CLOCK_DAYS_PER_YEAR;
        clock->year++;
    }
}
