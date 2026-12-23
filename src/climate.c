#include "climate.h"

#include <math.h>
#include <stdint.h>

#include "vec.h"

#define YEAR_DAYS 365.0

/* Chosen: the rain rates so low that heavy rain and storms come within hours of play and the year
 * still has its rain, wind of force 2 to 8 on the scale of Beaufort, once the hour has its share.
 * How much warmer and damper than the month is balanced so that, with the share of the hours that
 * each regime has, the months keep their normals. */
const RegimeAir REGIME_AIR[REGIME_COUNT] = {
    [REGIME_CLEAR] = { "clear", 0.0f, 0.0f, 0.0f, 2.5f, 1.0f, -0.12f },
    [REGIME_FAIR] = { "fair", 0.35f, 0.2f, 0.0f, 3.5f, 0.6f, -0.06f },
    [REGIME_OVERCAST] = { "overcast", 0.92f, 0.08f, 0.0f, 4.0f, -0.3f, 0.02f },
    [REGIME_DRIZZLE] = { "drizzle", 1.0f, 0.0f, 0.5f, 5.5f, -3.0f, 0.18f },
    [REGIME_RAIN] = { "rain", 1.0f, 0.0f, 3.0f, 8.0f, -4.0f, 0.26f },
    [REGIME_HEAVY_RAIN] = { "heavy rain", 1.0f, 0.0f, 12.0f, 12.0f, -4.5f, 0.28f },
    [REGIME_STORM] = { "storm", 1.0f, 0.0f, 16.0f, 16.0f, -5.0f, 0.28f },
};

/* Temperature, humidity and most frequent wind direction are the normals 1991 to 2020 of the
 * Japan Meteorological Agency for Kyoto (station 47759); directions pass 360 so that neighbours
 * lie close; the last four columns are fitted. The fog is that of Toyooka (47747), 68.7 days a
 * year: basins with a river have it in the country around, while the city itself has 0.3 a year. */
static const struct {
    int32_t days;
    Climate normal;
} MONTHS[12] = {
    { 31, { 4.8f, 0.67f, 270.0f, 1.56f, 0.52f, 0.62f, 0.54f } },
    { 28, { 5.4f, 0.65f, 292.5f, 1.58f, 0.68f, 0.68f, 0.48f } },
    { 31, { 8.8f, 0.61f, 337.5f, 1.41f, 0.81f, 0.95f, 0.40f } },
    { 30, { 14.4f, 0.59f, 382.5f, 1.21f, 0.84f, 1.06f, 0.44f } },
    { 31, { 19.5f, 0.60f, 405.0f, 1.96f, 0.68f, 1.46f, 0.20f } },
    { 30, { 23.3f, 0.66f, 382.5f, 4.32f, 0.72f, 1.69f, 0.12f } },
    { 31, { 27.3f, 0.69f, 382.5f, 3.10f, 0.71f, 1.97f, 0.15f } },
    { 31, { 28.5f, 0.66f, 382.5f, 1.90f, 0.53f, 1.90f, 0.02f } },
    { 30, { 24.4f, 0.67f, 360.0f, 2.06f, 0.67f, 1.79f, 0.33f } },
    { 31, { 18.4f, 0.68f, 360.0f, 1.20f, 0.61f, 1.76f, 0.73f } },
    { 30, { 12.5f, 0.68f, 360.0f, 1.06f, 0.55f, 1.04f, 0.64f } },
    { 31, { 7.2f, 0.68f, 292.5f, 1.13f, 0.59f, 0.65f, 0.43f } },
};
enum { MONTH_COUNT = sizeof MONTHS / sizeof MONTHS[0] };

typedef enum {
    ODDS_ALWAYS,
    ODDS_GREY,
    ODDS_WET,
    ODDS_INTENSE,
    ODDS_STORM,
} OddsBy;

typedef struct {
    Regime from, to;
    float per_hour;
    OddsBy by;
} RegimeChange;

/* No station publishes such odds. Fitted, with grey, wet and intense of MONTHS, to the agency's
 * normals of each month: days with 1 mm of rain or more, rain in mm, cloud cover. The days with
 * more than 10, 30 and 50 mm, which were not fitted, come out right within a third. How long a
 * regime lasts, 1 over the sum of its odds, is a guess. */
static const RegimeChange CHANGES[] = {
    { REGIME_CLEAR, REGIME_FAIR, 0.10f, ODDS_ALWAYS },
    { REGIME_FAIR, REGIME_CLEAR, 0.08f, ODDS_ALWAYS },
    { REGIME_FAIR, REGIME_STORM, 0.002f, ODDS_STORM },
    { REGIME_FAIR, REGIME_OVERCAST, 0.10f, ODDS_GREY },
    { REGIME_FAIR, REGIME_DRIZZLE, 0.015f, ODDS_WET },
    { REGIME_OVERCAST, REGIME_FAIR, 0.07f, ODDS_ALWAYS },
    { REGIME_OVERCAST, REGIME_STORM, 0.003f, ODDS_STORM },
    { REGIME_OVERCAST, REGIME_DRIZZLE, 0.035f, ODDS_WET },
    { REGIME_DRIZZLE, REGIME_OVERCAST, 0.25f, ODDS_ALWAYS },
    { REGIME_DRIZZLE, REGIME_RAIN, 0.12f, ODDS_INTENSE },
    { REGIME_RAIN, REGIME_OVERCAST, 0.12f, ODDS_ALWAYS },
    { REGIME_RAIN, REGIME_DRIZZLE, 0.22f, ODDS_ALWAYS },
    { REGIME_RAIN, REGIME_HEAVY_RAIN, 0.04f, ODDS_INTENSE },
    { REGIME_HEAVY_RAIN, REGIME_RAIN, 0.50f, ODDS_ALWAYS },
    { REGIME_HEAVY_RAIN, REGIME_STORM, 0.05f, ODDS_ALWAYS },
    { REGIME_STORM, REGIME_OVERCAST, 0.30f, ODDS_ALWAYS },
    { REGIME_STORM, REGIME_RAIN, 0.60f, ODDS_ALWAYS },
};
enum { CHANGE_COUNT = sizeof CHANGES / sizeof CHANGES[0] };

static Climate blend_climate(const Climate *a, const Climate *b, float t);
static float odds_multiplier(OddsBy by, const Climate *climate);

Climate climate_on(double day_of_year) {
    double d = fmod(day_of_year - 1.0, YEAR_DAYS);
    if (d < 0.0) {
        d += YEAR_DAYS;
    }
    double prev_mid = -0.5 * (double)MONTHS[MONTH_COUNT - 1].days;
    double day_start = 0.0;
    for (int32_t i = 0; i < MONTH_COUNT; i++) {
        const double mid = day_start + 0.5 * (double)MONTHS[i].days;
        if (d < mid) {
            const int32_t prev = (i + MONTH_COUNT - 1) % MONTH_COUNT;
            const float t = (float)((d - prev_mid) / (mid - prev_mid));
            return blend_climate(&MONTHS[prev].normal, &MONTHS[i].normal, t);
        }
        prev_mid = mid;
        day_start += (double)MONTHS[i].days;
    }
    const double next_mid = day_start + 0.5 * (double)MONTHS[0].days;
    const float t = (float)((d - prev_mid) / (next_mid - prev_mid));
    return blend_climate(&MONTHS[MONTH_COUNT - 1].normal, &MONTHS[0].normal, t);
}

Regime climate_next_regime(Regime now, const Climate *climate, float draw) {
    float low = draw;
    float high = 1.0f - draw;
    for (int32_t i = 0; i < CHANGE_COUNT; i++) {
        const RegimeChange *row = &CHANGES[i];
        if (row->from != now) {
            continue;
        }
        float *bucket = row->to < row->from ? &low : &high;
        *bucket -= row->per_hour * odds_multiplier(row->by, climate);
        if (*bucket < 0.0f) {
            return row->to;
        }
    }
    return now;
}

static Climate blend_climate(const Climate *a, const Climate *b, float t) {
    return (Climate){
        .temp_c = lerpf(a->temp_c, b->temp_c, t),
        .humidity = lerpf(a->humidity, b->humidity, t),
        .wind_from_deg = lerpf(a->wind_from_deg, b->wind_from_deg, t),
        .grey = lerpf(a->grey, b->grey, t),
        .wet = lerpf(a->wet, b->wet, t),
        .intense = lerpf(a->intense, b->intense, t),
        .foggy = lerpf(a->foggy, b->foggy, t),
    };
}

static float odds_multiplier(OddsBy by, const Climate *climate) {
    switch (by) {
    case ODDS_ALWAYS: return 1.0f;
    case ODDS_GREY: return climate->grey;
    case ODDS_WET: return climate->wet;
    case ODDS_INTENSE: return climate->intense;
    case ODDS_STORM: return climate->wet * climate->intense;
    }
    return 1.0f;
}
