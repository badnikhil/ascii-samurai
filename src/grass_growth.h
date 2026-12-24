/* grass_growth: cut grass grows back, by the calendar and the warmth of the season. */
#ifndef GRASS_GROWTH_H
#define GRASS_GROWTH_H
#include "clock.h"
#include "grass.h"

/* dL/dt = r L (1 - L / full) + start, on a warm day: what is left of the leaves feeds the growth,
 * and the stores of the roots give the start. */
#define GRASS_GROWS_PER_DAY 0.25f
#define GRASS_STARTS_CM_PER_DAY 0.3f

/* the awake ground every step, after ground_step */
void grass_step_growth(Grass *grass, const SimClock *clock);
/* the same for a tile that slept; the ground calls it (GroundLayer) */
void grass_growth_catch_up(void *grass, GroundRect tile, float elapsed_calendar_s);

/* the length after so many warm days; full_cm at most */
float grass_grown_cm(float length_cm, float full_cm, float warm_days);
/* Days between two moments of the calendar, each counted by how warm it is for these grasses, which
 * rest in winter: none below 10 degrees, a whole one from 25. */
float grass_warm_days(double from_day, double to_day);
#endif
