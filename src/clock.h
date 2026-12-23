/* clock: simulation time. `step` counts fixed steps of SIM_DT_S real seconds,
 * the time every mechanical system integrates. The calendar (time of day, day
 * of the year, season, year) runs `time_scale` times faster: at the default 60
 * a game day is 24 real minutes while a falling body still takes real seconds.
 * There is no second scale for growth: grass regrows at its real rate per game
 * day. A system that integrates over calendar time (regrowth, drying) uses
 * clock_calendar_dt_s per step; one that needs to know when it is (sun, moon)
 * or how long it slept reads clock_calendar_day, which also follows a jump made
 * with clock_set_calendar. Nothing reads wall time. */
#ifndef CLOCK_H
#define CLOCK_H
#include <stdint.h>

#define SIM_HZ 60
#define SIM_DT_S (1.0f / SIM_HZ)

#define CLOCK_DAY_S 86400.0
#define CLOCK_HOUR_S 3600.0
#define CLOCK_DAYS_PER_YEAR 365     /* no leap days */
#define CLOCK_START_DAY_OF_YEAR 172 /* the summer solstice */
#define CLOCK_START_DAY_S 21600.0   /* 06:00 */
#define CLOCK_START_YEAR 1
/* The day each season begins: the equinoxes and solstices of a year whose June solstice is day
 * 172, on their usual dates (20 March, 21 June, 23 September, 21 December). */
#define CLOCK_SPRING_FIRST_DAY 79
#define CLOCK_SUMMER_FIRST_DAY 172
#define CLOCK_AUTUMN_FIRST_DAY 266
#define CLOCK_WINTER_FIRST_DAY 355
#define CLOCK_SET_MAX_S (1000.0 * CLOCK_DAYS_PER_YEAR * CLOCK_DAY_S) /* 1000 years either way */
#define CLOCK_TIME_SCALE_DEFAULT 60.0f  /* one game day = 24 real minutes */
#define CLOCK_TIME_SCALE_MAX 5184000.0f /* CLOCK_DAY_S * SIM_HZ: one game day per step */

typedef struct {
    uint32_t step;       /* fixed steps since clock_init */
    double day_s;        /* calendar seconds since local midnight, [0, CLOCK_DAY_S) */
    int32_t day_of_year; /* 1..CLOCK_DAYS_PER_YEAR */
    int32_t year;
    float time_scale; /* calendar seconds per real second, 0..CLOCK_TIME_SCALE_MAX */
} SimClock;

typedef struct {
    int32_t hour, minute, second;
} ClockTime;

typedef struct {
    int32_t month, day; /* from 1 */
} ClockDate;

typedef enum { SEASON_SPRING, SEASON_SUMMER, SEASON_AUTUMN, SEASON_WINTER, SEASON_COUNT } Season;

void clock_init(SimClock *clock); /* step 0, 06:00 on day 172 of year 1, the default time scale */
void clock_step(SimClock *clock); /* one fixed step: SIM_DT_S real, clock_calendar_dt_s calendar */
/* Sets the date and time. day_s outside a day and day_of_year outside a year carry into the next
 * unit in either direction, so "one hour on" is clock_set_calendar(c, c->day_of_year, c->day_s +
 * CLOCK_HOUR_S) at any time of day. A day_s beyond +/- CLOCK_SET_MAX_S, or NaN, changes nothing. */
void clock_set_calendar(SimClock *clock, int32_t day_of_year, double day_s);
void clock_set_time_scale(SimClock *clock, float time_scale); /* clamped to the valid range */

float clock_calendar_dt_s(const SimClock *clock); /* calendar seconds covered by one step */
/* calendar time as one number: days since 00:00 on day 1 of year 1 */
double clock_calendar_day(const SimClock *clock);
float clock_hour(const SimClock *clock); /* time of day in hours, [0, 24) */
ClockTime clock_time_of_day(const SimClock *clock);
ClockDate clock_date(const SimClock *clock);
Season clock_season(const SimClock *clock); /* by day of the year; winter spans the new year */
uint32_t clock_hash(const SimClock *clock);
#endif
