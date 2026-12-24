/* atmosphere: the weather against the normals of Kyoto, its fronts, and that the hour alone decides
 * it */
#include "check.h"

#include <math.h>
#include <string.h>

#include "atmosphere.h"
#include "clock.h"

#define SEED 7
#define YEARS 30
#define MONTHS 12
#define STEPS_PER_HOUR 4
#define STEPS_PER_DAY (STEPS_PER_HOUR * CLOCK_HOURS_PER_DAY)
#define MINUTE (1.0 / (CLOCK_HOURS_PER_DAY * 60)) /* in days */
#define SECOND (1.0 / CLOCK_DAY_S)
#define DT_S (1.0f / 60)
#define FRONT_SEARCH_HOURS 20000

static const AtmosphereConfig KYOTO = { SEED, 1 };

typedef struct {
    double temp_c, high_c, low_c; /* means of the days */
    double rain_mm, rain_days, cloud, fog_days;
} MonthWeather;

typedef struct {
    MonthWeather month[MONTHS];
    double regime_share[REGIME_COUNT];
    double year_rain_mm[YEARS];
} Weather;

static const int32_t MONTH_DAYS[MONTHS] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

static bool weather_setup(Weather *fixture);
static void weather_teardown(Weather *fixture);
static void add_day(Atmosphere *air, int32_t day, MonthWeather *month, Weather *weather);
static double front_day(Atmosphere *air);
static double difference(const Atmosphere *a, const Atmosphere *b);
static bool hash_moved(const Atmosphere *air, uint32_t *hash);

FIXTURE(Weather, weather_setup, weather_teardown)

/* the agency's normals 1991 to 2020 for Kyoto; days with 1 mm or more */
TEST_F(Weather, months_have_the_weather_of_kyoto) {
    static const struct {
        double temp_c, high_c, low_c, rain_days, cloud;
    } NORMAL[MONTHS] = {
        { 4.8, 9.1, 1.5, 6.4, 0.68 },     { 5.4, 10.0, 1.6, 7.3, 0.69 },
        { 8.8, 14.1, 4.3, 9.5, 0.68 },    { 14.4, 20.1, 9.2, 9.4, 0.66 },
        { 19.5, 25.1, 14.5, 9.7, 0.73 },  { 23.3, 28.1, 19.2, 11.5, 0.84 },
        { 27.3, 32.0, 23.6, 11.6, 0.80 }, { 28.5, 33.7, 24.7, 8.3, 0.72 },
        { 24.4, 29.2, 20.7, 9.8, 0.74 },  { 18.4, 23.4, 14.4, 8.2, 0.65 },
        { 12.5, 17.3, 8.4, 6.3, 0.62 },   { 7.2, 11.6, 3.5, 6.6, 0.63 },
    };
    for (int32_t i = 0; i < MONTHS; i++) {
        const MonthWeather *is = &fixture->month[i];
        CHECK_NEAR(is->temp_c, NORMAL[i].temp_c, 1.3);
        CHECK_NEAR(is->high_c, NORMAL[i].high_c, 1.8);
        CHECK_NEAR(is->low_c, NORMAL[i].low_c, 1.8);
        CHECK_NEAR(is->cloud, NORMAL[i].cloud, 0.06);
        CHECK_NEAR(is->rain_days, NORMAL[i].rain_days, 2.2);
    }
}

/* normals: 1523 mm on 104.6 days, 756 mm of them from June to September. A single month hangs on a
 * few storms, also in the mean of 30 years. */
TEST_F(Weather, years_have_the_rain_of_kyoto) {
    double rain_mm = 0, summer_mm = 0, rain_days = 0;
    for (int32_t i = 0; i < MONTHS; i++) {
        rain_mm += fixture->month[i].rain_mm;
        summer_mm += i >= 5 && i <= 8 ? fixture->month[i].rain_mm : 0;
        rain_days += fixture->month[i].rain_days;
    }
    CHECK_REL(rain_mm, 1523, 0.1);
    CHECK_REL(summer_mm, 756, 0.15);
    CHECK_REL(rain_days, 104.6, 0.07);
    for (int32_t i = 0; i < YEARS; i++) {
        CHECK(fixture->year_rain_mm[i] > 700 && fixture->year_rain_mm[i] < 2700);
    }
}

/* the shares that the odds of climate.c lead to in the long run, worked out from them apart */
TEST_F(Weather, regimes_have_their_share_of_the_hours) {
    static const double SHARE[REGIME_COUNT] = { 0.167, 0.210, 0.541, 0.051, 0.027, 0.0028, 0.0021 };
    for (int32_t i = 0; i < REGIME_COUNT; i++) {
        CHECK_NEAR(fixture->regime_share[i], SHARE[i], 0.05 * SHARE[i] + 0.0007);
    }
}

/* the agency's 68.7 days in the basin of Toyooka, most of them in October and November; here a day
 * with half an hour of calm air near its dew point, which is what fog will be made of */
TEST_F(Weather, clear_nights_of_autumn_end_in_fog) {
    double fog_days = 0;
    for (int32_t i = 0; i < MONTHS; i++) {
        fog_days += fixture->month[i].fog_days;
    }
    CHECK_REL(fog_days, 68.7, 0.12);
    CHECK_NEAR(fixture->month[9].fog_days, 11.2, 2);
    CHECK_NEAR(fixture->month[10].fog_days, 11.1, 2);
    CHECK(fixture->month[7].fog_days < 2.5);
}

/* so a player sees each kind of weather: a day of play is 2.5 days of the calendar an hour */
TEST(first_storm_of_a_summer_comes_within_five_hours_of_play) {
    enum { SEEDS = 300, HOURS_IN_5_H = 300 };
    int32_t with_storm = 0;
    for (uint32_t seed = 1; seed <= SEEDS; seed++) {
        Atmosphere air;
        atmosphere_init(&air, &(AtmosphereConfig){ seed, 1 }, 171.25);
        const int32_t first = air.hour;
        while (air.hour < first + HOURS_IN_5_H && air.regime != REGIME_STORM) {
            atmosphere_step(&air, (air.hour + 1.5) / CLOCK_HOURS_PER_DAY, DT_S);
        }
        with_storm += air.regime == REGIME_STORM;
    }
    CHECK(with_storm > SEEDS / 2);
}

TEST(nothing_jumps_and_the_dew_point_stays_below_the_temperature) {
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 0);
    double most_cloud = 0, most_wind_mps = 0, most_temp_c = 0, most_rain_part = 0;
    for (int32_t i = 1; i < 60 * 24 * 365; i++) {
        const Atmosphere last = air;
        atmosphere_step(&air, i * MINUTE, DT_S);
        const Vec2 turned = vec2_sub(air.wind_mean_mps, last.wind_mean_mps);
        const double rain_change = fabs((double)(air.rain_rate_mm_h - last.rain_rate_mm_h));
        most_cloud = fmax(most_cloud, fabs((double)(air.cloud_cover - last.cloud_cover)));
        most_wind_mps = fmax(most_wind_mps, (double)vec2_len(turned));
        most_temp_c = fmax(most_temp_c, fabs((double)(air.temp_c - last.temp_c)));
        most_rain_part = fmax(most_rain_part, rain_change / 87.5);
        CHECK(air.dew_point_c <= air.temp_c);
        CHECK(air.cloud_cover >= 0 && air.cloud_cover <= 1 && air.rain_rate_mm_h >= 0);
    }
    CHECK(most_cloud < 0.03);
    CHECK(most_wind_mps < 1.5); /* a storm of 22 m/s that turns by 130 degrees */
    CHECK(most_temp_c < 0.4);
    CHECK(most_rain_part < 0.1);
}

/* from the hour before on, minute by minute */
TEST(wind_rises_before_every_rain_out_of_an_open_sky_without_a_lull) {
    enum { FRONTS = 100 };
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 0);
    for (int32_t front = 0; front < FRONTS; front++) {
        const double rain_day = front_day(&air);
        REQUIRE(rain_day > 0);
        Atmosphere look = air;
        atmosphere_settle(&look, rain_day - 60 * MINUTE);
        const float open_mps = vec2_len(look.wind_mean_mps);
        for (int32_t minute = 59; minute > 0; minute--) {
            atmosphere_step(&look, rain_day - minute * MINUTE, DT_S);
            CHECK(vec2_len(look.wind_mean_mps) > 0.999f * open_mps);
        }
        CHECK(vec2_len(look.wind_mean_mps) > open_mps);
    }
}

/* three hours before a rain it is open; when it sets in the sky has closed and the wind has risen
 * and come round, before a drop falls */
TEST(clouds_and_wind_come_before_the_rain) {
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 100);
    const double rain_day = front_day(&air);
    REQUIRE(rain_day > 0);
    atmosphere_settle(&air, rain_day - 61 * MINUTE);
    const Atmosphere open = air;
    CHECK(open.cloud_cover < 0.6f && open.next >= REGIME_DRIZZLE);
    CHECK_NEAR(open.next_in_s, 61 * 60, 1);
    atmosphere_settle(&air, rain_day - 0.5 * MINUTE);
    CHECK(air.cloud_cover > 0.85f);
    CHECK_NEAR(air.rain_rate_mm_h, 0.0, 0.0);
    CHECK(vec2_len(air.wind_mean_mps) > vec2_len(open.wind_mean_mps));
    atmosphere_settle(&air, rain_day + 40 * MINUTE);
    CHECK(air.rain_rate_mm_h > 0.05f);
    CHECK(air.visibility_m < open.visibility_m);
    CHECK(air.temp_c - air.dew_point_c < open.temp_c - open.dew_point_c);
}

/* ---- the hour alone decides ---- */

TEST(played_and_jumped_to_is_the_same_weather) {
    const double from = 171.25, to = 174.6;
    Atmosphere played, fast, jumped;
    atmosphere_init(&played, &KYOTO, from);
    fast = jumped = played;
    for (int32_t i = 1; i <= (int32_t)((to - from) / SECOND); i++) {
        atmosphere_step(&played, from + i * SECOND, DT_S);
    }
    atmosphere_step(&played, to, DT_S);
    for (int32_t i = 1; i <= 100; i++) {
        atmosphere_step(&fast, from + (to - from) * i / 100, DT_S);
    }
    atmosphere_step(&jumped, 9000, DT_S);
    atmosphere_step(&jumped, 2.5, DT_S); /* back again */
    atmosphere_step(&jumped, to, DT_S);
    CHECK_NEAR(difference(&played, &fast), 0.0, 0.01);
    CHECK_NEAR(difference(&played, &jumped), 0.0, 0.01);
    CHECK_INT(played.regime, jumped.regime);
    CHECK_INT(played.next, jumped.next);
    CHECK_INT(played.next_hour, jumped.next_hour);
}

/* where it never rains: there some hours need a longer look back than the first one */
TEST(every_hour_settled_at_has_the_regime_that_was_stepped_to) {
    Atmosphere stepped, settled;
    atmosphere_init(&stepped, &(AtmosphereConfig){ SEED, 0 }, 0);
    settled = stepped;
    for (int32_t hour = 1; hour < 6000; hour++) {
        const double day = (hour + 0.5) / CLOCK_HOURS_PER_DAY;
        atmosphere_step(&stepped, day, DT_S);
        atmosphere_settle(&settled, day);
        CHECK_INT(settled.regime, stepped.regime);
    }
}

/* a new game starts at 06:00; the evening before is open for whoever starts there */
TEST(first_twelve_hours_of_a_game_are_fair_on_every_seed) {
    for (uint32_t seed = 0; seed < 300; seed++) {
        Atmosphere air;
        atmosphere_init(&air, &(AtmosphereConfig){ seed, ATMOSPHERE_RAIN_SHARE_MAX }, 171);
        for (int32_t quarter = 0; quarter < 4 * 18; quarter++) {
            atmosphere_step(&air, 171 + quarter * 15 * MINUTE, DT_S);
            CHECK(air.regime <= REGIME_FAIR && air.cloud_cover < 0.56f);
            CHECK_NEAR(air.rain_rate_mm_h, 0.0, 0.0);
        }
    }
}

TEST(clock_that_stands_still_changes_nothing) {
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 50.3);
    const uint32_t hash = atmosphere_hash(&air);
    for (int32_t i = 0; i < 100; i++) {
        atmosphere_step(&air, 50.3, DT_S);
    }
    CHECK_INT(atmosphere_hash(&air), hash);
}

TEST(rain_share_of_0_keeps_the_sky_open_and_2_makes_it_rain_more) {
    Atmosphere dry, wet, kyoto;
    atmosphere_init(&dry, &(AtmosphereConfig){ SEED, 0 }, 0);
    atmosphere_init(&wet, &(AtmosphereConfig){ SEED, 2 }, 0);
    atmosphere_init(&kyoto, &KYOTO, 0);
    double wet_mm = 0, kyoto_mm = 0;
    for (int32_t i = 1; i < 5 * 365 * 24; i++) {
        const double day = (double)i / CLOCK_HOURS_PER_DAY;
        atmosphere_step(&dry, day, DT_S);
        atmosphere_step(&wet, day, DT_S);
        atmosphere_step(&kyoto, day, DT_S);
        CHECK(dry.regime <= REGIME_FAIR && dry.cloud_cover < 0.56f);
        wet_mm += (double)wet.rain_rate_mm_h;
        kyoto_mm += (double)kyoto.rain_rate_mm_h;
    }
    CHECK(wet_mm > 1.5 * kyoto_mm);
}

/* the values go on from where they are, on the way to the weather of the new share */
TEST(new_rain_share_is_the_weather_from_now_on) {
    Atmosphere changed, always_dry;
    atmosphere_init(&changed, &KYOTO, 100);
    while (changed.cloud_cover < 0.9f) {
        atmosphere_step(&changed, changed.calendar_day + 1.0 / CLOCK_HOURS_PER_DAY, DT_S);
    }
    const double day = changed.calendar_day;
    const float cover = changed.cloud_cover;
    atmosphere_set_rain_share(&changed, 0);
    CHECK_NEAR(changed.cloud_cover, cover, 0.0);
    CHECK(changed.regime <= REGIME_FAIR);
    atmosphere_step(&changed, day + 0.4, DT_S);
    atmosphere_init(&always_dry, &(AtmosphereConfig){ SEED, 0 }, day + 0.4);
    CHECK_NEAR(difference(&changed, &always_dry), 0.0, 0.01);
}

TEST(rain_share_stays_within_its_limits) {
    static const struct {
        float asked, is;
    } SHARES[] = { { -1, 0 }, { 0.5f, 0.5f }, { 3, 2 }, { NAN, 0 } };
    for (size_t i = 0; i < sizeof SHARES / sizeof SHARES[0]; i++) {
        Atmosphere air;
        atmosphere_init(&air, &(AtmosphereConfig){ SEED, SHARES[i].asked }, 0);
        CHECK_NEAR(air.config.rain_share, SHARES[i].is, 0.0);
        atmosphere_set_rain_share(&air, SHARES[i].asked);
        CHECK_NEAR(air.config.rain_share, SHARES[i].is, 0.0);
    }
}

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

/* half a year later at 15:00 and at sunrise: Kyoto's clear days */
TEST(days_are_warmest_at_three_and_coldest_at_sunrise) {
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 0);
    atmosphere_hold(&air, REGIME_CLEAR);
    float highest_c = -99, lowest_c = 99;
    int32_t highest = 0, lowest = 0;
    for (int32_t minute = 0; minute < 24 * 60; minute++) {
        atmosphere_settle(&air, 200 + minute * MINUTE);
        if (air.temp_c > highest_c) {
            highest_c = air.temp_c;
            highest = minute;
        }
        if (air.temp_c < lowest_c) {
            lowest_c = air.temp_c;
            lowest = minute;
        }
    }
    CHECK_INT(highest, 15 * 60);
    CHECK(lowest > 4 * 60 + 30 && lowest < 5 * 60 + 30);
    CHECK_NEAR(highest_c - lowest_c, 13.0, 0.1);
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

/* 25 C and a dew point of 15 C are 14.6 hPa apart; the wind of 10 m/s is 7.2 at 2 m; 26 % of what
 * that gives */
TEST(wet_things_dry_faster_in_dry_wind) {
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 0);
    air.temp_c = 25;
    air.dew_point_c = 15;
    air.wind_mean_mps = (Vec2){ 0, 10 };
    CHECK_REL(atmosphere_evaporation_mm_h(&air), 0.308, 0.02);
    CHECK_REL(atmosphere_relative_humidity(&air), 0.538, 0.01);
    air.dew_point_c = 25;
    CHECK_NEAR(atmosphere_evaporation_mm_h(&air), 0.0, 0.0);
}

/* 11.6 km at 1 mm/h alone, 30 km in clean air: 8.4 together */
TEST(rain_shortens_the_sight) {
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 0);
    atmosphere_hold(&air, REGIME_CLEAR);
    atmosphere_settle(&air, 0);
    CHECK_NEAR(air.visibility_m, 30000, 1);
    atmosphere_hold(&air, REGIME_HEAVY_RAIN);
    atmosphere_settle(&air, 0);
    CHECK_REL(air.visibility_m, 1 / (1 / 30000.0 + pow(12, 0.63) / 11600), 1e-4);
}

/* ---- determinism ---- */

TEST(week_of_weather_is_the_golden_one) {
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 171.25);
    uint32_t hash = 0;
    for (int32_t i = 1; i <= 7 * 24 * 60; i++) {
        atmosphere_step(&air, 171.25 + i * MINUTE, DT_S);
        hash = hash * 31 + atmosphere_hash(&air);
    }
    CHECK_GOLDEN("week", hash);
}

TEST(hash_sees_a_change_in_every_part_of_the_state) {
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 171.25);
    uint32_t hash = atmosphere_hash(&air);
    float *const values[] = { &air.temp_c,           &air.dew_point_c,  &air.cloud_cover,
                              &air.rain_rate_mm_h,   &air.visibility_m, &air.wind_mean_mps.x,
                              &air.wind_mean_mps.y,  &air.warmer_c,     &air.humidity_at_mean,
                              &air.config.rain_share };
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) {
        *values[i] += 0.5f;
        CHECK(hash_moved(&air, &hash));
    }
    air.regime = (Regime)(air.regime ^ 1);
    CHECK(hash_moved(&air, &hash));
    air.ahead = (Regime)(air.ahead ^ 1);
    CHECK(hash_moved(&air, &hash));
    air.is_held = true;
    CHECK(hash_moved(&air, &hash));
    air.calendar_day += SECOND;
    CHECK(hash_moved(&air, &hash));
    air.config.seed++;
    CHECK(hash_moved(&air, &hash));
    air.held_rain_mm_h = 4;
    CHECK(hash_moved(&air, &hash));
}

static bool weather_setup(Weather *fixture) {
    memset(fixture, 0, sizeof *fixture);
    Atmosphere air;
    atmosphere_init(&air, &KYOTO, 0);
    int32_t day = 0;
    for (int32_t year = 0; year < YEARS; year++) {
        for (int32_t i = 0; i < MONTHS; i++) {
            const double before_mm = fixture->month[i].rain_mm;
            for (int32_t last = day + MONTH_DAYS[i]; day < last; day++) {
                add_day(&air, day, &fixture->month[i], fixture);
            }
            fixture->year_rain_mm[year] += (fixture->month[i].rain_mm - before_mm) * YEARS;
        }
    }
    return true;
}

static void weather_teardown(Weather *fixture) {
    (void)fixture;
}

static void add_day(Atmosphere *air, int32_t day, MonthWeather *month, Weather *weather) {
    const double days = (double)YEARS * MONTH_DAYS[month - weather->month];
    double rain_mm = 0;
    int32_t foggy_steps = 0;
    float high_c = -99, low_c = 99;
    for (int32_t i = 1; i <= STEPS_PER_DAY; i++) {
        atmosphere_step(air, day + (double)i / STEPS_PER_DAY, DT_S);
        rain_mm += (double)air->rain_rate_mm_h / STEPS_PER_HOUR;
        foggy_steps += air->temp_c - air->dew_point_c < 1 && air->rain_rate_mm_h <= 0 &&
                       vec2_len(air->wind_mean_mps) < 3;
        high_c = fmaxf(high_c, air->temp_c);
        low_c = fminf(low_c, air->temp_c);
        month->temp_c += (double)air->temp_c / (STEPS_PER_DAY * days);
        month->cloud += (double)air->cloud_cover / (STEPS_PER_DAY * days);
        weather->regime_share[air->regime] += 1.0 / (YEARS * 365.0 * STEPS_PER_DAY);
    }
    month->high_c += (double)high_c / days;
    month->low_c += (double)low_c / days;
    month->rain_mm += rain_mm / YEARS;
    month->fog_days += foggy_steps >= STEPS_PER_HOUR / 2 ? 1.0 / YEARS : 0;
    month->rain_days += rain_mm >= 1 ? 1.0 / YEARS : 0;
}

/* the hour, as a day of the calendar, in which it begins to rain out of a sky that was clear,
 * or fair, for three hours; 0: none */
static double front_day(Atmosphere *air) {
    const int32_t first = air->hour;
    int32_t open_hours = 0;
    Regime last = air->regime;
    while (air->hour < first + FRONT_SEARCH_HOURS) {
        atmosphere_step(air, (air->hour + 1.5) / CLOCK_HOURS_PER_DAY, DT_S);
        if (air->regime >= REGIME_DRIZZLE && open_hours >= 3) {
            return (double)air->hour / CLOCK_HOURS_PER_DAY;
        }
        const bool same = air->regime == last;
        last = air->regime;
        open_hours = last > REGIME_FAIR ? 0 : same ? open_hours + 1 : 1;
    }
    return 0;
}

static double difference(const Atmosphere *a, const Atmosphere *b) {
    double worst = fabs((double)(a->temp_c - b->temp_c));
    worst = fmax(worst, fabs((double)(a->dew_point_c - b->dew_point_c)));
    worst = fmax(worst, fabs((double)(a->cloud_cover - b->cloud_cover)));
    worst = fmax(worst, fabs((double)(a->rain_rate_mm_h - b->rain_rate_mm_h)));
    return fmax(worst, (double)vec2_len(vec2_sub(a->wind_mean_mps, b->wind_mean_mps)));
}

static bool hash_moved(const Atmosphere *air, uint32_t *hash) {
    const uint32_t before = *hash;
    *hash = atmosphere_hash(air);
    return *hash != before;
}
