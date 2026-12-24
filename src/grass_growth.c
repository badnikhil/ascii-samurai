#include "grass_growth.h"

#include <math.h>

#include "climate.h"
#include "grass_trail.h"
#include "hash.h"

#define TICKS_PER_DAY 4.0 /* a tick adds some 1.3 cm at the best of times */
/* Both are grasses of warm countries: at rest below some 10 degrees; Imperata grew best at 29 by
 * day and 23 by night. */
#define RESTS_BELOW_C 10.0f
#define GROWS_BEST_C 25.0f
#define LONGEST_DAYS 366 /* a summer is in it, after which all is full-grown */
#define ROUNDS_SALT 0x67726f77u

static void grow(Grass *grass, GroundRect awake, double from_day, double to_day);
static bool is_cut_somewhere(const Grass *grass, GroundRect rect);

void grass_step_growth(Grass *grass, const SimClock *clock) {
    if (grass->is_sown) {
        const double to_day = clock_calendar_day(clock);
        grow(grass, grass->grid->active, to_day - (double)clock_calendar_dt_s(clock) / CLOCK_DAY_S,
             to_day);
    }
}

void grass_growth_catch_up(void *state, GroundRect tile, float elapsed_calendar_s) {
    Grass *grass = state;
    if (grass->is_sown) {
        const double to_day = grass->grid->calendar_day;
        grow(grass, tile, to_day - (double)elapsed_calendar_s / CLOCK_DAY_S, to_day);
    }
}

/* The two lengths at which the equation stands still are `over`, a little more than full, and
 * `under`, below 0; between them (L - over) / (L - under) dies away exponentially. */
float grass_grown_cm(float length_cm, float full_cm, float warm_days) {
    const float r = GRASS_GROWS_PER_DAY;
    const float rate = sqrtf(r * r + 4 * r * GRASS_STARTS_CM_PER_DAY / full_cm);
    const float over = full_cm * (r + rate) / (2 * r), under = full_cm * (r - rate) / (2 * r);
    const float left = (length_cm - over) / (length_cm - under) * expf(-rate * warm_days);
    return fminf((over - left * under) / (1 - left), full_cm);
}

float grass_warm_days(double from_day, double to_day) {
    const double from = fmax(from_day, to_day - LONGEST_DAYS);
    const int32_t parts = (int32_t)ceil(to_day - from);
    const double part = (to_day - from) / fmax(parts, 1);
    float warm_days = 0;
    for (int32_t i = 0; i < parts; i++) {
        const double day = from + ((double)i + 0.5) * part; /* from 0, climate counts from 1 */
        const float warm_c = climate_on(day + 1).temp_c - RESTS_BELOW_C;
        warm_days += (float)part * clampf(warm_c / (GROWS_BEST_C - RESTS_BELOW_C), 0, 1);
    }
    return warm_days;
}

/* A cell holds whole centimetres. What is less is rounded up as often as it makes out of one, so
 * that nothing is lost over many ticks and cells; the field comes up a little uneven by it. */
static void grow(Grass *grass, GroundRect awake, double from_day, double to_day) {
    const int32_t ticks = grass_ticks_between(from_day, to_day, TICKS_PER_DAY);
    const GroundRect rect = ground_clip(grass->grid, awake);
    if (ticks == 0 || !is_cut_somewhere(grass, rect)) {
        return;
    }
    const float warm_days = grass_warm_days(to_day - ticks / TICKS_PER_DAY, to_day);
    if (warm_days == 0) {
        return; /* winter; and no rounding gives or takes a centimetre */
    }
    const uint32_t tick = (uint32_t)(int64_t)floor(to_day * TICKS_PER_DAY);
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const int32_t i = ground_index(grass->grid, ix, iy);
            if (grass->length_cm[i] >= grass->max_length_cm[i]) {
                continue;
            }
            const float rounding = hash_unit(ix, iy, grass->seed ^ ROUNDS_SALT ^ tick);
            const float grown =
                grass_grown_cm(grass->length_cm[i], grass->max_length_cm[i], warm_days);
            grass->length_cm[i] = (uint8_t)fminf(floorf(grown + rounding), grass->max_length_cm[i]);
        }
    }
}

/* PERF: a plain loop over bytes, which gcc vectorises: nearly always there is nothing to do */
static bool is_cut_somewhere(const Grass *grass, GroundRect rect) {
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        const uint8_t *length = grass->length_cm + ground_index(grass->grid, rect.ix0, iy);
        const uint8_t *full = grass->max_length_cm + ground_index(grass->grid, rect.ix0, iy);
        uint8_t shorter = 0;
        for (int32_t col = 0; col < rect.ix1 - rect.ix0; col++) {
            shorter |= length[col] < full[col];
        }
        if (shorter) {
            return true;
        }
    }
    return false;
}
