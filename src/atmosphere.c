#include "atmosphere.h"

#include <math.h>
#include <string.h>

#include "celestial.h"
#include "clock.h"
#include "fnv.h"
#include "hash.h"
#include "humidity.h"
#include "noise.h"
#include "sun.h"
#include "wind.h"

#define HOURS_PER_DAY ((double)CLOCK_HOURS_PER_DAY)
#define MINUTE_S 60.0f

/* What the air follows its hour with. Clouds that close are 80 % there when the rain begins, and
 * neither they nor the wind change by more than 3 % of their range in a minute. */
#define FRONT_LAG_S (35 * MINUTE_S) /* clouds and wind */
#define AIR_LAG_S (20 * MINUTE_S)   /* warmth and vapour */
#define RAIN_LAG_S (10 * MINUTE_S)
#define HELD_LAG_S (20.0f / 3)  /* real; 95 % of the way in 20 s */
#define HELD_RAIN_SOONER 0.6f   /* times that lag, once the sky lets it fall */
#define SINGLE_DROPS_MM_H 0.1f /* with them every held rain begins; from there it grows by so */
#define RAIN_GROWS 3.0f        /* many e-foldings in its lag, however hard it is going to be */
#define RAINS_FROM_COVER 0.35f
#define POURS_FROM_COVER 0.90f
#define COVER_WHILE_IT_RAINS 0.90f
#define LETS_CLOUDS_GO_MM_H 2.0f
#define HELD_DRIZZLE_BELOW 1.5f /* mm/h: the regime for a rain that is held */
#define HELD_MODERATE_BELOW 8.0f
#define RAIN_TRACE_MM_H 0.05f /* the last of a shower */
#define STEP_S 0.999    /* calendar; shorter steps would get lost in the rounding of a float */
#define SETTLE_DAYS 0.5 /* after twenty lags nothing is left of where the air began */

/* the hour's own share of its regime */
#define RAIN_LEAST 0.25f
#define RAIN_MOST 1.75f
#define WIND_LEAST 0.6f
#define WIND_MOST 1.4f
#define WET_WIND_LEAST 1.0f /* the wind rises before every rain out of an open sky */
/* a regime that is held blows at least so hard that the grass of the scenes shows it */
#define HELD_WIND_LEAST_MPS 3.9f
/* Colder and warmer air masses, a few days each: temperatures wander by 2 C about the season's. */
#define AIR_MASS_HOURS 60.0f
#define AIR_MASS_C_PER_NOISE 12.0f
/* the wind wanders by some 40 degrees about where it mostly comes from */
#define WIND_WANDER_HOURS 8.0f
#define WIND_WANDER_DEG_PER_NOISE 230.0f
#define NOISE_MEAN 0.5f
#define NOISE_LANE_Y 0.37f /* off the lattice lines, where the noise is flat */
/* ahead of a front warm air streams in from the sea in the south-east */
#define FRONT_WIND_FROM_DEG 135.0f

/* Fog mornings: in some of the open nights the air is calm and so damp that it cools down to its
 * dew point before the sun warms it. How many, says climate.c. */
#define FOG_DAMPER 0.2f
#define FOG_CALM 0.35f /* of the wind */
#define FOG_LIFTS_HOUR 7

/* A new game opens under an open sky: the first twelve hours of the first day it can begin on are
 * never worse than fair, and the night before, whose clouds would still be there. */
#define GAME_START_HOUR                                    \
    ((CLOCK_START_DAY_OF_YEAR - 1) * CLOCK_HOURS_PER_DAY + \
     (int32_t)(CLOCK_START_DAY_S / CLOCK_HOUR_S))
#define OPENING_FIRST_HOUR (GAME_START_HOUR - 9)
#define OPENING_LAST_HOUR (GAME_START_HOUR + 12)

/* Day and night: coldest at sunrise, warmest at 15:00. Half the difference between them, under a
 * clear sky and under full cover: gives the mean daily highs and lows of the normals. */
#define WARMEST_S (15 * CLOCK_HOUR_S)
#define SWING_CLEAR_C 6.5f
#define SWING_COVERED_C 3.0f

/* How far one sees: 30 km in clean air, chosen; in rain 11.6 R^-0.63 km (Atlas 1953). What two
 * things take from the light adds up, so the inverses do. */
#define CLEAN_AIR_VISIBILITY_M 30000.0f
#define RAIN_VISIBILITY_M 11600.0f
#define RAIN_VISIBILITY_POWER 0.63f

/* Every hour of the past hides in the present one, but the regimes that would have come of
 * different pasts merge, half of them within a day. */
#define MERGE_HOURS 128
#define MERGE_HOURS_MAX 4096
#define FORECAST_HOURS_MAX 720
#define SUM_STEPS_PER_HOUR 4

enum {                    /* of hashes */
       LANE_REGIME = 141, /* any would do: this one gives seed 7 an open sunset on day 175 and an
                             open night under the full moon of day 187, for the pictures */
       LANE_CLOUD = 1,
       LANE_RAIN,
       LANE_WIND,
       LANE_WANDER,
       LANE_AIR_MASS,
       LANE_FOG
};

typedef struct { /* the parts of the way to the target that are still to go after a while */
    float front, air, rain;
} WayLeft;

static float allowed_share(float rain_share);
static Regime regime_with_rain(float rate_mm_h);
static void start_at(Atmosphere *air, double calendar_day);
static void advance_to(Atmosphere *air, double calendar_day);
static WayLeft way_left_after(float calendar_s);
static AirTarget held_way(const Atmosphere *air);
static float rain_grown(float rate_mm_h, float lags);
static void approach(Atmosphere *air, const AirTarget *to, WayLeft left);
static Vec2 wind_on_the_way(Vec2 from_mps, Vec2 to_mps, float left);
static void enter_hour(Atmosphere *air, int32_t hour, Regime regime);
static void find_next_regime(Atmosphere *air);
static Regime regime_of_hour(const AtmosphereConfig *config, int32_t hour);
static Regime regime_after(const AtmosphereConfig *config, int32_t hour, Regime regime);
static void step_regimes(const AtmosphereConfig *config, int32_t hour, Regime *regimes,
                         int32_t count);
static bool all_are_the_same(const Regime from[REGIME_COUNT]);
static Climate climate_of_hour(const AtmosphereConfig *config, int32_t hour);
static AirTarget target_of(const Atmosphere *air);
static bool is_fog_morning(const Atmosphere *air, int32_t hour, float foggy);
static AirTarget air_in_hour(const Atmosphere *air, int32_t hour, Regime regime);
static float draw_of(const Atmosphere *air, int32_t hour, int32_t lane);
static float drift_of(const Atmosphere *air, float lattices, int32_t lane);
static Vec2 wind_from(float from_deg, float speed_mps);
static void work_out(Atmosphere *air);
static float day_swing(double calendar_day);
static float visibility_in(float rain_rate_mm_h);
static int32_t hour_of(double calendar_day);

void atmosphere_init(Atmosphere *air, const AtmosphereConfig *config, double calendar_day) {
    memset(air, 0, sizeof *air);
    air->config = *config;
    air->config.rain_share = allowed_share(config->rain_share);
    atmosphere_settle(air, calendar_day);
}

void atmosphere_settle(Atmosphere *air, double calendar_day) {
    start_at(air, air->is_held ? calendar_day : calendar_day - SETTLE_DAYS);
    approach(air, &air->target, (WayLeft){ 0, 0, 0 });
    if (!air->is_held) {
        advance_to(air, calendar_day);
    }
    work_out(air);
}

void atmosphere_step(Atmosphere *air, double calendar_day, float dt_s) {
    const double elapsed_days = calendar_day - air->calendar_day;
    if (air->is_held) {
        const float lag_s = air->held_lag_s > 0 ? air->held_lag_s : HELD_LAG_S;
        const float left = expf(-dt_s / lag_s), rain_lags = dt_s / (HELD_RAIN_SOONER * lag_s);
        const float rain_most = rain_grown(air->rain_rate_mm_h, rain_lags);
        start_at(air, calendar_day);
        const AirTarget to = held_way(air);
        approach(air, &to, (WayLeft){ left, left, expf(-rain_lags) });
        air->rain_rate_mm_h = fminf(air->rain_rate_mm_h, rain_most);
    } else if (elapsed_days < 0 || elapsed_days > SETTLE_DAYS) {
        atmosphere_settle(air, calendar_day);
    } else if (elapsed_days * CLOCK_DAY_S >= STEP_S) {
        advance_to(air, calendar_day);
    }
    work_out(air);
}

void atmosphere_hold(Atmosphere *air, Regime regime) {
    air->is_held = true;
    air->held_lag_s = 0;
    air->holds_cold = false;
    air->held_rain_mm_h = 0;
    enter_hour(air, air->hour, regime);
}

void atmosphere_hold_rain(Atmosphere *air, float rate_mm_h) {
    air->is_held = true;
    air->held_lag_s = 0;
    air->holds_cold = false;
    air->held_rain_mm_h = rate_mm_h;
    enter_hour(air, air->hour, regime_with_rain(rate_mm_h));
}

void atmosphere_hurry(Atmosphere *air, float lag_s) {
    air->held_lag_s = lag_s;
}

void atmosphere_hold_snow(Atmosphere *air, float rate_mm_h, float temp_c) {
    atmosphere_hold_rain(air, rate_mm_h);
    air->holds_cold = true;
    air->held_c = temp_c;
}

void atmosphere_release(Atmosphere *air) {
    air->is_held = false;
    air->held_lag_s = 0;
    air->holds_cold = false;
    air->held_rain_mm_h = 0;
    enter_hour(air, air->hour, regime_of_hour(&air->config, air->hour));
}

void atmosphere_set_rain_share(Atmosphere *air, float rain_share) {
    const float share = allowed_share(rain_share);
    if (share != air->config.rain_share) {
        air->config.rain_share = share;
        start_at(air, air->calendar_day);
    }
}

float atmosphere_relative_humidity(const Atmosphere *air) {
    return humidity_saturation_hpa(air->dew_point_c) / humidity_saturation_hpa(air->temp_c);
}

float atmosphere_evaporation_mm_h(const Atmosphere *air) {
    const float deficit_hpa =
        humidity_saturation_hpa(air->temp_c) - humidity_saturation_hpa(air->dew_point_c);
    const float at_2_m = wind_height_factor(2, WIND_ROUGHNESS_SHORT_GRASS_M);
    return humidity_evaporation_mm_h(air->temp_c, deficit_hpa,
                                     at_2_m * vec2_len(air->wind_mean_mps));
}

AtmosphereSum atmosphere_sum(const Atmosphere *air, double from_day, double to_day) {
    AtmosphereSum sum = { 0, 0 };
    if (!(to_day > from_day)) {
        return sum;
    }
    Atmosphere look = *air;
    const double days = to_day - from_day;
    const int32_t steps = (int32_t)ceil(days * HOURS_PER_DAY * SUM_STEPS_PER_HOUR);
    const float step_h = (float)(days * HOURS_PER_DAY / steps);
    atmosphere_settle(&look, from_day);
    for (int32_t i = 0; i < steps; i++) { /* the middle of each step stands for it */
        atmosphere_step(&look, from_day + (i + 0.5) * days / steps, 0);
        sum.rain_mm += look.rain_rate_mm_h * step_h;
        sum.drying_mm += atmosphere_evaporation_mm_h(&look) * step_h;
    }
    return sum;
}

/* The rest of the state follows from these and the seed. */
uint32_t atmosphere_hash(const Atmosphere *air) {
    const float values[] = { air->temp_c,           air->dew_point_c,      air->cloud_cover,
                             air->rain_rate_mm_h,   air->wind_mean_mps.x,  air->wind_mean_mps.y,
                             air->warmer_c,         air->humidity_at_mean, air->visibility_m,
                             air->config.rain_share };
    const int32_t chain[] = { (int32_t)air->regime, (int32_t)air->ahead, air->is_held };
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, values, sizeof values);
    hash = fnv1a_bytes(hash, chain, sizeof chain);
    hash = fnv1a_bytes(hash, &air->calendar_day, sizeof air->calendar_day);
    if (air->held_rain_mm_h > 0) {
        hash = fnv1a_bytes(hash, &air->held_rain_mm_h, sizeof air->held_rain_mm_h);
    }
    return fnv1a_bytes(hash, &air->config.seed, sizeof air->config.seed);
}

/* NaN becomes 0 */
static float allowed_share(float rain_share) {
    return fminf(fmaxf(rain_share, 0), ATMOSPHERE_RAIN_SHARE_MAX);
}

/* a storm is more than its rain: it is not among them */
static Regime regime_with_rain(float rate_mm_h) {
    return rate_mm_h <= 0                    ? REGIME_CLEAR
           : rate_mm_h < HELD_DRIZZLE_BELOW  ? REGIME_DRIZZLE
           : rate_mm_h < HELD_MODERATE_BELOW ? REGIME_RAIN
                                             : REGIME_HEAVY_RAIN;
}

/* on the way to what this moment asks for, wherever the values are */
static void start_at(Atmosphere *air, double calendar_day) {
    const int32_t hour = hour_of(calendar_day);
    air->calendar_day = calendar_day;
    enter_hour(air, hour, air->is_held ? air->regime : regime_of_hour(&air->config, hour));
}

/* hour by hour, for the target stands still within one; so the way is exact for steps of any size
 */
static void advance_to(Atmosphere *air, double calendar_day) {
    for (;;) {
        const double hour_end = (air->hour + 1) / HOURS_PER_DAY;
        const double until = fmin(calendar_day, hour_end);
        const double elapsed_s = (until - air->calendar_day) * CLOCK_DAY_S;
        approach(air, &air->target, way_left_after((float)elapsed_s));
        air->calendar_day = until;
        if (until < hour_end) {
            return;
        }
        enter_hour(air, air->hour + 1, air->ahead);
    }
}

static WayLeft way_left_after(float calendar_s) {
    return (WayLeft){ expf(-calendar_s / FRONT_LAG_S), expf(-calendar_s / AIR_LAG_S),
                      expf(-calendar_s / RAIN_LAG_S) };
}

/* The chain of regimes knows an hour ahead that it will rain; what is held comes unannounced. */
static AirTarget held_way(const Atmosphere *air) {
    AirTarget to = air->target;
    const float lets = smoothf(RAINS_FROM_COVER, POURS_FROM_COVER, air->cloud_cover);
    const float still = fminf(air->rain_rate_mm_h / LETS_CLOUDS_GO_MM_H, 1);
    to.rain_rate_mm_h *= lets * lets;
    to.cloud_cover = fmaxf(to.cloud_cover, COVER_WHILE_IT_RAINS * still);
    return to;
}

/* the hardest it can have become after so many of its lags */
static float rain_grown(float rate_mm_h, float lags) {
    return (rate_mm_h + SINGLE_DROPS_MM_H) * expf(RAIN_GROWS * lags) - SINGLE_DROPS_MM_H;
}

static void approach(Atmosphere *air, const AirTarget *to, WayLeft left) {
    air->cloud_cover = lerpf(to->cloud_cover, air->cloud_cover, left.front);
    air->wind_mean_mps = wind_on_the_way(air->wind_mean_mps, to->wind_mps, left.front);
    air->warmer_c = lerpf(to->warmer_c, air->warmer_c, left.air);
    air->humidity_at_mean = lerpf(to->humidity_at_mean, air->humidity_at_mean, left.air);
    air->rain_rate_mm_h = lerpf(to->rain_rate_mm_h, air->rain_rate_mm_h, left.rain);
    if (to->rain_rate_mm_h <= 0 && air->rain_rate_mm_h < RAIN_TRACE_MM_H) {
        air->rain_rate_mm_h = 0;
    }
}

/* Strength and heading each by itself: on the straight way from one wind to its opposite there
 * would be a calm. */
static Vec2 wind_on_the_way(Vec2 from_mps, Vec2 to_mps, float left) {
    const float to = vec2_len(to_mps), speed_mps = lerpf(to, vec2_len(from_mps), left);
    const float across = to_mps.x * from_mps.y - to_mps.y * from_mps.x;
    const float turn_rad = atan2f(across, vec2_dot(to_mps, from_mps));
    return to > 0 ? vec2_scale(vec2_rot(to_mps, turn_rad * left), speed_mps / to) : to_mps;
}

static void enter_hour(Atmosphere *air, int32_t hour, Regime regime) {
    air->hour = hour;
    air->regime = regime;
    air->ahead = air->is_held ? regime : regime_after(&air->config, hour, regime);
    find_next_regime(air);
    air->target = target_of(air);
}

static void find_next_regime(Atmosphere *air) {
    air->next = air->ahead;
    air->next_hour = air->hour + 1;
    while (!air->is_held && air->next == air->regime &&
           air->next_hour < air->hour + FORECAST_HOURS_MAX) {
        air->next = regime_after(&air->config, air->next_hour, air->next);
        air->next_hour++;
    }
}

/* Every regime is tried as the one it was some days ago: once all of them have led to the same one,
 * it is the regime of this hour whatever was before (coupling from the past, Propp and Wilson
 * 1996). MERGE_HOURS were enough for all of 100000 hours of Kyoto, and for 1999 of 2000 where it
 * never rains; twice as many for all of those too. */
static Regime regime_of_hour(const AtmosphereConfig *config, int32_t hour) {
    for (int32_t back = MERGE_HOURS; back <= MERGE_HOURS_MAX; back *= 2) {
        Regime from[REGIME_COUNT];
        for (int32_t i = 0; i < REGIME_COUNT; i++) {
            from[i] = (Regime)i;
        }
        for (int32_t past = hour - back; past < hour; past++) {
            step_regimes(config, past, from, REGIME_COUNT);
        }
        if (all_are_the_same(from)) {
            return from[0];
        }
    }
    return REGIME_FAIR;
}

static bool all_are_the_same(const Regime from[REGIME_COUNT]) {
    for (int32_t i = 1; i < REGIME_COUNT; i++) {
        if (from[i] != from[0]) {
            return false;
        }
    }
    return true;
}

static Regime regime_after(const AtmosphereConfig *config, int32_t hour, Regime regime) {
    step_regimes(config, hour, &regime, 1);
    return regime;
}

/* each from what it is in this hour to what follows it, all on the draw of the coming hour */
static void step_regimes(const AtmosphereConfig *config, int32_t hour, Regime *regimes,
                         int32_t count) {
    const Climate climate = climate_of_hour(config, hour + 1);
    const float draw = hash_unit(hour + 1, LANE_REGIME, config->seed);
    const bool is_opening = hour + 1 >= OPENING_FIRST_HOUR && hour + 1 <= OPENING_LAST_HOUR;
    for (int32_t i = 0; i < count; i++) {
        regimes[i] = climate_next_regime(regimes[i], &climate, draw);
        if (is_opening && regimes[i] > REGIME_FAIR) {
            regimes[i] = REGIME_FAIR;
        }
    }
}

static Climate climate_of_hour(const AtmosphereConfig *config, int32_t hour) {
    Climate climate = climate_on(1 + hour / HOURS_PER_DAY);
    climate.grey *= config->rain_share;
    climate.wet *= config->rain_share;
    return climate;
}

/* of now and the coming hour, the cloudier sky and the stronger wind */
static AirTarget target_of(const Atmosphere *air) {
    AirTarget target = air_in_hour(air, air->hour, air->regime);
    const AirTarget soon = air_in_hour(air, air->hour + 1, air->ahead);
    target.cloud_cover = fmaxf(target.cloud_cover, soon.cloud_cover);
    if (vec2_len(soon.wind_mps) > vec2_len(target.wind_mps)) {
        target.wind_mps = soon.wind_mps;
    }
    if (air->held_rain_mm_h > 0) {
        target.rain_rate_mm_h = air->held_rain_mm_h;
    }
    return target;
}

static AirTarget air_in_hour(const Atmosphere *air, int32_t hour, Regime regime) {
    const Climate climate = climate_of_hour(&air->config, hour);
    const RegimeAir *of = &REGIME_AIR[regime];
    const float from_deg = regime >= REGIME_DRIZZLE ? FRONT_WIND_FROM_DEG : climate.wind_from_deg;
    const float wander_deg =
        WIND_WANDER_DEG_PER_NOISE * drift_of(air, (float)hour / WIND_WANDER_HOURS, LANE_WANDER);
    const float air_mass_c =
        AIR_MASS_C_PER_NOISE * drift_of(air, (float)hour / AIR_MASS_HOURS, LANE_AIR_MASS);
    const bool has_fog = regime <= REGIME_FAIR && is_fog_morning(air, hour, climate.foggy);
    const float wind_least = regime >= REGIME_DRIZZLE ? WET_WIND_LEAST : WIND_LEAST;
    const float wind_share =
        (has_fog ? FOG_CALM : 1) * lerpf(wind_least, WIND_MOST, draw_of(air, hour, LANE_WIND));
    const float wind_mps = fmaxf(of->wind_mps * wind_share, air->is_held ? HELD_WIND_LEAST_MPS : 0);
    const float rain_share = lerpf(RAIN_LEAST, RAIN_MOST, draw_of(air, hour, LANE_RAIN));
    const float damp = climate.humidity + of->damper + (has_fog ? FOG_DAMPER : 0);
    return (AirTarget){
        .cloud_cover = of->cloud + of->cloud_spread * (2 * draw_of(air, hour, LANE_CLOUD) - 1),
        .rain_rate_mm_h = of->rain_mm_h * rain_share,
        .warmer_c = of->warmer_c + air_mass_c,
        .humidity_at_mean = damp,
        .wind_mps = wind_from(from_deg + wander_deg, wind_mps),
    };
}

static bool is_fog_morning(const Atmosphere *air, int32_t hour, float foggy) {
    const int32_t day = (int32_t)floor(hour / HOURS_PER_DAY);
    return !air->is_held && hour - day * CLOCK_HOURS_PER_DAY < FOG_LIFTS_HOUR &&
           hash_unit(day, LANE_FOG, air->config.seed) < foggy;
}

/* 0..1, the hour's own; a regime that is held keeps to the middle */
static float draw_of(const Atmosphere *air, int32_t hour, int32_t lane) {
    return air->is_held ? 0.5f : hash_unit(hour, lane, air->config.seed);
}

/* slow noise about 0, one lattice after another; none while a regime is held */
static float drift_of(const Atmosphere *air, float lattices, int32_t lane) {
    const uint32_t seed = hash_u32(air->config.seed + (uint32_t)lane);
    return air->is_held ? 0 : noise2(lattices, NOISE_LANE_Y, seed) - NOISE_MEAN;
}

static Vec2 wind_from(float from_deg, float speed_mps) {
    const float from_rad = from_deg * (float)CELESTIAL_RAD_PER_DEG; /* clockwise from north */
    return (Vec2){ -speed_mps * sinf(from_rad), -speed_mps * cosf(from_rad) };
}

/* what does not lag of its own: it follows from the rest and the hour of the day */
static void work_out(Atmosphere *air) {
    const float mean_c = climate_on(1 + air->calendar_day).temp_c + air->warmer_c;
    const float swing_c = lerpf(SWING_CLEAR_C, SWING_COVERED_C, air->cloud_cover);
    air->temp_c = air->holds_cold ? air->held_c : mean_c + swing_c * day_swing(air->calendar_day);
    const float vapour_hpa = air->humidity_at_mean * humidity_saturation_hpa(mean_c);
    air->dew_point_c = fminf(humidity_dew_point_c(vapour_hpa), air->temp_c);
    air->visibility_m = visibility_in(air->rain_rate_mm_h);
    air->next_in_s =
        air->is_held ? 0
                     : (float)((air->next_hour / HOURS_PER_DAY - air->calendar_day) * CLOCK_DAY_S);
}

/* -1 at sunrise, 1 at 15:00, half a cosine each way */
static float day_swing(double calendar_day) {
    const double day = floor(calendar_day), time_s = (calendar_day - day) * CLOCK_DAY_S;
    const double coldest_s = sunrise_s((int32_t)day + 1, SITE_LATITUDE_RAD);
    const bool warms = time_s >= coldest_s && time_s < WARMEST_S;
    if (warms) {
        return -cosf(PI_F * (float)((time_s - coldest_s) / (WARMEST_S - coldest_s)));
    }
    const double since_s =
        time_s < coldest_s ? time_s + CLOCK_DAY_S - WARMEST_S : time_s - WARMEST_S;
    return cosf(PI_F * (float)(since_s / (CLOCK_DAY_S - WARMEST_S + coldest_s)));
}

static float visibility_in(float rain_rate_mm_h) {
    const float rain_per_m = powf(rain_rate_mm_h, RAIN_VISIBILITY_POWER) / RAIN_VISIBILITY_M;
    return 1 / (1 / CLEAN_AIR_VISIBILITY_M + rain_per_m);
}

static int32_t hour_of(double calendar_day) {
    return (int32_t)floor(calendar_day * HOURS_PER_DAY);
}
