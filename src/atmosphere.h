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
/* what falls below this is meant to be snow */
#define ATMOSPHERE_SNOW_BELOW_C 1.0f

typedef struct {
    uint32_t seed;
    float rain_share; /* how often it clouds over and rains: 1 as in Kyoto, 0 never; up to
                         ATMOSPHERE_RAIN_SHARE_MAX */
} AtmosphereConfig;

typedef struct { /* what the air is on its way to */
    float cloud_cover, rain_rate_mm_h, warmer_c, humidity;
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
    double calendar_day; /* the moment the values above stand at */
    int32_t hour;        /* of the calendar, counted from its first */
    Regime ahead;        /* the regime of the hour after it */
    int32_t next_hour;   /* the first one of `next` */
    AirTarget target;    /* for the whole hour */
    float warmer_c;      /* than the season's mean, without the swing of day and night */
    float humidity;      /* relative, at the mean temperature of the day */
} Atmosphere;

/* calendar_day: clock_calendar_day. The air is that of the moment at once. */
void atmosphere_init(Atmosphere *air, const AtmosphereConfig *config, double calendar_day);
/* dt_s: real seconds, the pace at which the air follows a regime that is held. A calendar that has
 * leapt more than half a day, or back, puts the air at that moment at once. */
void atmosphere_step(Atmosphere *air, double calendar_day, float dt_s);
/* the air of that moment, or of the held regime, without any lag */
void atmosphere_settle(Atmosphere *air, double calendar_day);
/* Holds one regime; the air gets there in about 20 real seconds, however fast the calendar runs */
void atmosphere_hold(Atmosphere *air, Regime regime);
void atmosphere_release(Atmosphere *air); /* the chain goes on where the calendar is */
/* how fast a wet surface in the open dries, not counting sunshine on it */
float atmosphere_evaporation_mm_h(const Atmosphere *air);
uint32_t atmosphere_hash(const Atmosphere *air);
#endif
