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
#define HELD_LAG_S (20.0f / 3) /* real; 95 % of the way in 20 s */
#define RAIN_TRACE_MM_H 0.05f  /* the last of a shower */
#define STEP_S 0.999    /* calendar; shorter steps would get lost in the rounding of a float */
#define SETTLE_DAYS 0.5 /* after twenty lags nothing is left of where the air began */

/* the hour's own share of its regime */
#define RAIN_LEAST 0.25f
#define RAIN_MOST 1.75f
#define WIND_LEAST 0.6f
#define WIND_MOST 1.4f
#define HUMIDITY_MOST 0.98f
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

enum { LANE_REGIME, LANE_CLOUD, LANE_RAIN, LANE_WIND, LANE_WANDER, LANE_AIR_MASS }; /* of hashes */

typedef struct { /* the parts of the way to the target that are still to go after a while */
    float front, air, rain;
} WayLeft;

static void start_at(Atmosphere *air, double calendar_day);
static void advance_to(Atmosphere *air, double calendar_day);
static WayLeft way_left_after(float calendar_s);
static void approach_target(Atmosphere *air, WayLeft left);
static void enter_hour(Atmosphere *air, int32_t hour, Regime regime);
static void find_next_regime(Atmosphere *air);
static Regime regime_of_hour(const AtmosphereConfig *config, int32_t hour);
static Regime regime_after(const AtmosphereConfig *config, int32_t hour, Regime regime);
static void step_regimes(const AtmosphereConfig *config, int32_t hour, Regime *regimes,
                         int32_t count);
static bool all_are_the_same(const Regime from[REGIME_COUNT]);
static Climate climate_of_hour(const AtmosphereConfig *config, int32_t hour);
static AirTarget target_of(const Atmosphere *air);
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
    air->config.rain_share = clampf(config->rain_share, 0, ATMOSPHERE_RAIN_SHARE_MAX);
    atmosphere_settle(air, calendar_day);
}

void atmosphere_settle(Atmosphere *air, double calendar_day) {
    start_at(air, air->is_held ? calendar_day : calendar_day - SETTLE_DAYS);
    approach_target(air, (WayLeft){ 0, 0, 0 });
    if (!air->is_held) {
        advance_to(air, calendar_day);
    }
    work_out(air);
}

void atmosphere_step(Atmosphere *air, double calendar_day, float dt_s) {
    const double elapsed_days = calendar_day - air->calendar_day;
    if (air->is_held) {
        const float left = expf(-dt_s / HELD_LAG_S);
        start_at(air, calendar_day);
        approach_target(air, (WayLeft){ left, left, left });
    } else if (elapsed_days < 0 || elapsed_days > SETTLE_DAYS) {
        atmosphere_settle(air, calendar_day);
    } else if (elapsed_days * CLOCK_DAY_S >= STEP_S) {
        advance_to(air, calendar_day);
    }
    work_out(air);
}

void atmosphere_hold(Atmosphere *air, Regime regime) {
    air->is_held = true;
    enter_hour(air, air->hour, regime);
}

void atmosphere_release(Atmosphere *air) {
    air->is_held = false;
    enter_hour(air, air->hour, regime_of_hour(&air->config, air->hour));
}

float atmosphere_evaporation_mm_h(const Atmosphere *air) {
    const float deficit_hpa =
        humidity_saturation_hpa(air->temp_c) - humidity_saturation_hpa(air->dew_point_c);
    const float at_2_m = wind_height_factor(2, WIND_ROUGHNESS_SHORT_GRASS_M);
    return humidity_evaporation_mm_h(deficit_hpa, at_2_m * vec2_len(air->wind_mean_mps));
}

/* The rest of the state follows from these and the seed. */
uint32_t atmosphere_hash(const Atmosphere *air) {
    const float values[] = { air->temp_c,           air->dew_point_c,     air->cloud_cover,
                             air->rain_rate_mm_h,   air->wind_mean_mps.x, air->wind_mean_mps.y,
                             air->warmer_c,         air->humidity,        air->visibility_m,
                             air->config.rain_share };
    const int32_t chain[] = { (int32_t)air->regime, (int32_t)air->ahead, air->is_held };
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, values, sizeof values);
    hash = fnv1a_bytes(hash, chain, sizeof chain);
    hash = fnv1a_bytes(hash, &air->calendar_day, sizeof air->calendar_day);
    return fnv1a_bytes(hash, &air->config.seed, sizeof air->config.seed);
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
        approach_target(air, way_left_after((float)elapsed_s));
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

static void approach_target(Atmosphere *air, WayLeft left) {
    const AirTarget *to = &air->target;
    air->cloud_cover = lerpf(to->cloud_cover, air->cloud_cover, left.front);
    air->wind_mean_mps = vec2_lerp(to->wind_mps, air->wind_mean_mps, left.front);
    air->warmer_c = lerpf(to->warmer_c, air->warmer_c, left.air);
    air->humidity = lerpf(to->humidity, air->humidity, left.air);
    air->rain_rate_mm_h = lerpf(to->rain_rate_mm_h, air->rain_rate_mm_h, left.rain);
    if (to->rain_rate_mm_h <= 0 && air->rain_rate_mm_h < RAIN_TRACE_MM_H) {
        air->rain_rate_mm_h = 0;
    }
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
 * 1996). MERGE_HOURS are enough for 999 hours of 1000, twice as many for all that were tried. */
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
    for (int32_t i = 0; i < count; i++) {
        regimes[i] = climate_next_regime(regimes[i], &climate, draw);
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
    const float wind_share = lerpf(WIND_LEAST, WIND_MOST, draw_of(air, hour, LANE_WIND));
    const float rain_share = lerpf(RAIN_LEAST, RAIN_MOST, draw_of(air, hour, LANE_RAIN));
    return (AirTarget){
        .cloud_cover = of->cloud + of->cloud_spread * (2 * draw_of(air, hour, LANE_CLOUD) - 1),
        .rain_rate_mm_h = of->rain_mm_h * rain_share,
        .warmer_c = of->warmer_c + air_mass_c,
        .humidity = fminf(climate.humidity + of->damper, HUMIDITY_MOST),
        .wind_mps = wind_from(from_deg + wander_deg, of->wind_mps * wind_share),
    };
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
    air->temp_c = mean_c + swing_c * day_swing(air->calendar_day);
    const float vapour_hpa = air->humidity * humidity_saturation_hpa(mean_c);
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
