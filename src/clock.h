/* clock: simulation time. `step` counts fixed steps of SIM_DT_S real seconds,
 * the time every mechanical system integrates. The calendar (time of day, day
 * of the year, year) runs `time_scale` times faster, so a game day is short
 * while a falling body still takes real seconds. Calendar-driven systems (sun,
 * regrowth, drying) use clock_calendar_dt_s; nothing reads wall time. */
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

void clock_init(SimClock *clock); /* step 0, 06:00 on day 172 of year 1, the default time scale */
void clock_step(SimClock *clock); /* one fixed step: SIM_DT_S real, clock_calendar_dt_s calendar */
/* Sets the date and time. day_s outside a day and day_of_year outside a year carry into the next
 * unit in either direction, so "one hour on" is clock_set_calendar(c, c->day_of_year, c->day_s +
 * CLOCK_HOUR_S) at any time of day. Both values must be finite. */
void clock_set_calendar(SimClock *clock, int32_t day_of_year, double day_s);
void clock_set_time_scale(SimClock *clock, float time_scale); /* clamped to the valid range */

float clock_calendar_dt_s(const SimClock *clock); /* calendar seconds covered by one step */
float clock_hour(const SimClock *clock);          /* time of day in hours, [0, 24) */
ClockTime clock_time_of_day(const SimClock *clock);
uint32_t clock_hash(const SimClock *clock);
#endif
