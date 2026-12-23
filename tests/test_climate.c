/* climate: the tables against the station's normals, and how one regime follows another */
#include "check.h"

#include <math.h>

#include "climate.h"

#define DAYS 365

static Climate mean_of_year(void);
static double odds_from_to(Regime from, Regime to, const Climate *climate);

/* the yearly means that the agency prints beside its months */
TEST(year_has_the_normals_of_the_station) {
    const Climate year = mean_of_year();
    CHECK_NEAR(year.temp_c, 16.2, 0.1);
    CHECK_NEAR(year.humidity, 0.65, 0.01);
}

TEST(middle_of_a_month_has_the_months_own_row) {
    CHECK_NEAR(climate_on(16.5).temp_c, 4.8, 1e-3);            /* January, 31 days */
    CHECK_NEAR(climate_on(212 + 1 + 15.5).temp_c, 28.5, 1e-3); /* August */
    const Climate july = climate_on(181 + 1 + 15.5);
    CHECK_NEAR(july.grey, 3.10, 1e-3);
    CHECK_NEAR(july.wet, 0.71, 1e-3);
    CHECK_NEAR(july.intense, 1.97, 1e-3);
    CHECK_NEAR(july.foggy, 0.15, 1e-3);
}

/* half way between the middles of December and January, on either side of the new year */
TEST(year_closes_without_a_step) {
    CHECK_NEAR(climate_on(1).temp_c, (4.8 + 7.2) / 2, 1e-3);
    CHECK_NEAR(climate_on(DAYS + 1).temp_c, climate_on(1).temp_c, 1e-4);
    CHECK_NEAR(climate_on(DAYS + 0.999).temp_c, climate_on(1).temp_c, 0.01);
    for (int32_t i = 0; i < 4 * DAYS; i++) {
        const Climate now = climate_on(1 + i * 0.25), next = climate_on(1.25 + i * 0.25);
        CHECK(fabsf(next.temp_c - now.temp_c) < 0.06f);
        CHECK(fabsf(next.wind_from_deg - now.wind_from_deg) < 0.8f);
    }
}

/* an overcast hour in the middle of June: 0.07 an hour that it opens, 0.035 x 0.72 that it drizzles
 */
TEST(odds_of_a_change_are_those_of_the_table) {
    const Climate june = climate_on(151 + 1 + 15);
    CHECK_NEAR(odds_from_to(REGIME_OVERCAST, REGIME_FAIR, &june), 0.07, 1e-3);
    CHECK_NEAR(odds_from_to(REGIME_OVERCAST, REGIME_DRIZZLE, &june), 0.0252, 1e-3);
    CHECK_NEAR(odds_from_to(REGIME_DRIZZLE, REGIME_RAIN, &june), 0.12 * 1.69, 1e-3);
    CHECK_NEAR(odds_from_to(REGIME_STORM, REGIME_OVERCAST, &june), 0.30, 1e-3);
    CHECK_NEAR(odds_from_to(REGIME_STORM, REGIME_RAIN, &june), 0.60, 1e-3);
    CHECK_NEAR(odds_from_to(REGIME_OVERCAST, REGIME_STORM, &june), 0.003 * 0.72 * 1.69, 4e-4);
    CHECK_NEAR(odds_from_to(REGIME_CLEAR, REGIME_OVERCAST, &june), 0.0, 0.0);
}

TEST(low_draw_makes_it_drier_and_a_high_one_wetter) {
    const Climate june = climate_on(151 + 1 + 15);
    for (int32_t regime = REGIME_FAIR; regime < REGIME_STORM; regime++) {
        CHECK(climate_next_regime((Regime)regime, &june, 0) < (Regime)regime);
        CHECK(climate_next_regime((Regime)regime, &june, 0.9999f) > (Regime)regime);
        CHECK_INT(climate_next_regime((Regime)regime, &june, 0.52f), regime);
    }
}

/* twice as much of everything is what the setting allows: the odds still fit into 1 */
TEST(odds_of_leaving_fit_into_one_also_at_twice_the_rain) {
    for (int32_t day = 1; day <= DAYS; day++) {
        Climate climate = climate_on(day);
        climate.grey *= 2;
        climate.wet *= 2;
        for (int32_t from = 0; from < REGIME_COUNT; from++) {
            CHECK(odds_from_to((Regime)from, (Regime)from, &climate) > 0);
        }
    }
}

static Climate mean_of_year(void) {
    double temp_c = 0, humidity = 0;
    for (int32_t day = 1; day <= DAYS; day++) {
        const Climate climate = climate_on(day + 0.5);
        temp_c += (double)climate.temp_c / DAYS;
        humidity += (double)climate.humidity / DAYS;
    }
    return (Climate){ .temp_c = (float)temp_c, .humidity = (float)humidity };
}

/* counted over evenly spread draws */
static double odds_from_to(Regime from, Regime to, const Climate *climate) {
    enum { DRAWS = 4000 };
    int32_t count = 0;
    for (int32_t i = 0; i < DRAWS; i++) {
        count += climate_next_regime(from, climate, ((float)i + 0.5f) / DRAWS) == to;
    }
    return (double)count / DRAWS;
}
