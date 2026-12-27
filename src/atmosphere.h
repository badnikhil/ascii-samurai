/* atmosphere: the slow state of the air over the whole island: how warm and damp it is, how much of
 * the sky is covered, how hard it rains, the mean wind. One value for everywhere; what varies from
 * place to place (gusts, clouds, showers, fog) is made from it by others. It knows no drops and
 * draws nothing.
 *
 * The weather is a chain of regimes (climate.h), one for each hour of the calendar. The seed fixes
 * the whole chain: the same hour has the same weather whether the game was played up to it or the
 * clock was set to it, forwards or back. The air follows the regimes with a lag, so nothing jumps.
 * Clouds and wind also look an hour ahead: before rain it clouds over and the wind rises and turns.
 *
 * A lag of minutes is calendar time: one game minute is a real second at the usual pace. */
#ifndef ATMOSPHERE_H
#define ATMOSPHERE_H
#include <stdbool.h>
#include <stdint.h>

#include "climate.h"
#include "vec.h"

#define ATMOSPHERE_RAIN_SHARE_MAX 2.0f
/* what falls is snow below the first, sleet between the two, rain above */
#define ATMOSPHERE_SNOW_BELOW_C 0.5f
#define ATMOSPHERE_SLEET_BELOW_C 2.0f

typedef struct {
    uint32_t seed;
    float rain_share; /* how often it clouds over and rains: 1 as in Kyoto, 0 never; up to
                         ATMOSPHERE_RAIN_SHARE_MAX */
} AtmosphereConfig;

typedef struct { /* what the air is on its way to */
    float cloud_cover, rain_rate_mm_h, warmer_c, humidity_at_mean;
    Vec2 wind_mps;
} AirTarget;

typedef struct {
    /* the air, for every reader */
    float temp_c, dew_point_c; /* the dew point is never above the temperature */
    float cloud_cover;         /* 0..1 */
    float rain_rate_mm_h;      /* as water, also where it is cold enough for snow */
    float visibility_m;        /* how far one sees through clean air and rain */
    Vec2 wind_mean_mps;        /* at 10 m, where the air goes; the gusts are the wind field's */
    Regime regime, next;       /* the regime of this hour, and the one it will change to */
    float next_in_s;           /* calendar seconds until then; 0 while a regime is held */

    /* its own */
    AtmosphereConfig config;
    bool is_held;
    float held_rain_mm_h;   /* 0: as much as the regime has */
    float held_lag_s;       /* 0: the usual one; see atmosphere_hurry */
    bool holds_cold;        /* and the temperature is held_c */
    float held_c;
    double calendar_day;    /* the moment the values above stand at */
    int32_t hour;           /* of the calendar, counted from its first */
    Regime ahead;           /* the regime of the hour after it */
    int32_t next_hour;      /* the first one of `next` */
    AirTarget target;       /* for the whole hour */
    float warmer_c;         /* than the season's mean, without the swing of day and night */
    float humidity_at_mean; /* relative, at the mean temperature of the day; that of the moment is
                               atmosphere_relative_humidity */
} Atmosphere;

/* calendar_day: clock_calendar_day. The air is that of the moment at once. */
void atmosphere_init(Atmosphere *air, const AtmosphereConfig *config, double calendar_day);
/* dt_s: real seconds, the pace at which the air follows a regime that is held. A calendar that has
 * leapt more than half a day, or back, puts the air at that moment at once. */
void atmosphere_step(Atmosphere *air, double calendar_day, float dt_s);
/* the air of that moment, or of the held regime, without any lag */
void atmosphere_settle(Atmosphere *air, double calendar_day);
/* Holds one regime; the air gets there in about 20 real seconds, however fast the calendar runs.
 * Rain waits until the clouds have drawn over, and they wait until it has stopped. */
void atmosphere_hold(Atmosphere *air, Regime regime);
/* the same with a regime that has about so much rain, and exactly so much of it; 0: a clear sky */
void atmosphere_hold_rain(Atmosphere *air, float rate_mm_h);
/* the same as cold as that all day and night: so much falls as snow, 0: a clear cold sky */
void atmosphere_hold_snow(Atmosphere *air, float rate_mm_h, float temp_c);
/* the air goes to what is held now with that lag, real seconds: 95 % of the way in three */
void atmosphere_hurry(Atmosphere *air, float lag_s);
void atmosphere_release(Atmosphere *air); /* the chain goes on where the calendar is */
/* How often it rains from now on. The weather is then that of the new share, past and future, and
 * the air goes there with its usual lags. */
void atmosphere_set_rain_share(Atmosphere *air, float rain_share);
float atmosphere_relative_humidity(const Atmosphere *air); /* 0..1, of the moment */
/* the part of what falls that comes down as rain, 0..1; the rest is snow */
static inline float atmosphere_melted(const Atmosphere *air) {
    return clampf((air->temp_c - ATMOSPHERE_SNOW_BELOW_C) /
                      (ATMOSPHERE_SLEET_BELOW_C - ATMOSPHERE_SNOW_BELOW_C),
                  0, 1);
}
/* how fast a wet surface in the open dries, not counting sunshine on it */
float atmosphere_evaporation_mm_h(const Atmosphere *air);

typedef struct {
    float rain_mm, drying_mm; /* drying as atmosphere_evaporation_mm_h */
} AtmosphereSum;
/* What fell and what could dry between two moments of the calendar, for ground that slept or for a
 * clock that was set. It works the weather out hour by hour: 2 us an hour, 17 ms for a year. A
 * regime that is held counts as held all the time. 0 when `to_day` is not after `from_day`. */
AtmosphereSum atmosphere_sum(const Atmosphere *air, double from_day, double to_day);
uint32_t atmosphere_hash(const Atmosphere *air);
#endif
