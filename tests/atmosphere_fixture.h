/* atmosphere_fixture: what the tests of atmosphere share: test_atmosphere.c,
 * test_atmosphere_held.c. */
#ifndef ATMOSPHERE_FIXTURE_H
#define ATMOSPHERE_FIXTURE_H
#include <math.h>

#include "atmosphere.h"
#include "clock.h"

#define SEED 7
#define MINUTE (1.0 / (CLOCK_HOURS_PER_DAY * 60)) /* in days */
#define SECOND (1.0 / CLOCK_DAY_S)
#define DT_S (1.0f / 60)

static const AtmosphereConfig KYOTO = { SEED, 1 };

static inline double difference(const Atmosphere *a, const Atmosphere *b);

static inline double difference(const Atmosphere *a, const Atmosphere *b) {
    double worst = fabs((double)(a->temp_c - b->temp_c));
    worst = fmax(worst, fabs((double)(a->dew_point_c - b->dew_point_c)));
    worst = fmax(worst, fabs((double)(a->cloud_cover - b->cloud_cover)));
    worst = fmax(worst, fabs((double)(a->rain_rate_mm_h - b->rain_rate_mm_h)));
    return fmax(worst, (double)vec2_len(vec2_sub(a->wind_mean_mps, b->wind_mean_mps)));
}
#endif
