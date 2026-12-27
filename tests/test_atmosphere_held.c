#include <math.h>

#include "check.h"

#include "atmosphere.h"
#include "atmosphere_fixture.h"

/* ---- between two moments ---- */

/* against the same 20 days in steps of a minute */
TEST(sum_between_two_moments_is_what_fell_and_dried_in_between) {
    Atmosphere air, played;
    atmosphere_init(&air, &KYOTO, 171.25);
    atmosphere_init(&played, &KYOTO, 180.3);
    double rain_mm = 0, drying_mm = 0;
    for (int32_t i = 1; i <= 20 * 24 * 60; i++) {
        atmosphere_step(&played, 180.3 + i * MINUTE, DT_S);
        rain_mm += (double)played.rain_rate_mm_h / 60;
        drying_mm += (double)atmosphere_evaporation_mm_h(&played) / 60;
    }
    const uint32_t before = atmosphere_hash(&air);
    const AtmosphereSum sum = atmosphere_sum(&air, 180.3, 200.3);
    REQUIRE(rain_mm > 10 && drying_mm > 5);
    CHECK_REL(sum.rain_mm, rain_mm, 0.02);
    CHECK_REL(sum.drying_mm, drying_mm, 0.01);
    CHECK_INT(atmosphere_hash(&air), before);
    CHECK_NEAR(atmosphere_sum(&air, 200.3, 180.3).drying_mm, 0.0, 0.0);
    CHECK_NEAR(atmosphere_sum(&air, 200.3, 200.3).drying_mm, 0.0, 0.0);
}

/* a day of 3 mm an hour */
TEST(sum_of_a_held_regime_is_that_of_the_regime) {
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 0);
    atmosphere_hold(&air, REGIME_RAIN);
    atmosphere_settle(&air, 0);
    CHECK_REL(atmosphere_sum(&air, 3, 4).rain_mm, 72, 1e-3);
}

/* ---- a regime that is held ---- */
TEST(held_regime_comes_in_20_seconds_however_fast_the_calendar_runs) {
    for (int32_t fast = 0; fast < 2; fast++) {
        const double step_days = fast ? 1 : SECOND;
        Atmosphere air;
        atmosphere_init(&air, &KYOTO, 10);
        atmosphere_hold(&air, REGIME_CLEAR);
        atmosphere_settle(&air, 10);
        CHECK_NEAR(air.cloud_cover, 0.0, 0.0);
        atmosphere_hold(&air, REGIME_RAIN);
        for (int32_t i = 1; i <= 20 * 60; i++) {
            atmosphere_step(&air, 10 + i * step_days, DT_S);
            CHECK(i > 60 || air.cloud_cover < 0.2f);
        }
        CHECK_NEAR(air.cloud_cover, 0.95, 0.01);
        CHECK_NEAR(air.rain_rate_mm_h, 3 * 0.95, 0.05);
        CHECK_INT(air.regime, REGIME_RAIN);
        atmosphere_release(&air);
        atmosphere_step(&air, 40, DT_S);
        Atmosphere never_held;
        atmosphere_init(&never_held, &KYOTO, 40);
        CHECK_NEAR(difference(&air, &never_held), 0.0, 1e-4);
    }
}

/* 3.9 m/s and more, or the grass of the scenes would hang still; rain comes from the south-east */
TEST(held_regime_has_a_wind_that_shows) {
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 0);
    atmosphere_hold(&air, REGIME_CLEAR);
    atmosphere_settle(&air, 171.5);
    CHECK_NEAR(vec2_len(air.wind_mean_mps), 3.9, 1e-3);
    atmosphere_hold(&air, REGIME_RAIN);
    atmosphere_settle(&air, 171.5);
    CHECK_NEAR(air.wind_mean_mps.x, -9.6 * sqrt(0.5), 1e-3);
    CHECK_NEAR(air.wind_mean_mps.y, 9.6 * sqrt(0.5), 1e-3);
}
