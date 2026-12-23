/* climate: what the weather is like at the site through the year, and the odds by which one kind of
 * weather follows another. Tables and pure functions; the weather itself is atmosphere.h.
 *
 * The site is Kyoto: the monthly normals of the Japan Meteorological Agency for 1991 to 2020. The
 * odds are fitted to them, so that a month has as many days with rain, as much rain and as
 * much cloud as it has there. */
#ifndef CLIMATE_H
#define CLIMATE_H

/* the kinds of weather, from dry to wet: the order matters to climate_next_regime */
typedef enum {
    REGIME_CLEAR,
    REGIME_FAIR,
    REGIME_OVERCAST,
    REGIME_DRIZZLE, /* the first one with rain */
    REGIME_RAIN,
    REGIME_HEAVY_RAIN,
    REGIME_STORM,
    REGIME_COUNT
} Regime;

typedef struct { /* the air that a regime tends to */
    const char *name;
    float cloud, cloud_spread; /* cover 0..1, and how far from it an hour may be */
    float rain_mm_h, wind_mps; /* the wind at 10 m */
    float warmer_c, damper;    /* than the season's mean; relative humidity as a part of 1 */
} RegimeAir;
extern const RegimeAir REGIME_AIR[REGIME_COUNT];

typedef struct { /* the season's means, and what the odds of a change are multiplied by */
    float temp_c, humidity;   /* relative humidity, 0..1 */
    float wind_from_deg;      /* where it mostly blows from; 0 north, 90 east, may pass 360 */
    float grey, wet, intense; /* clouds that close, rain that begins, rain that grows heavy */
    float foggy;              /* the part of the open nights that end in fog */
} Climate;

/* the monthly rows stand for the middle of their months; between them a straight line.
 * day_of_year: 1 at the start of 1 January; carries over the ends of the year */
Climate climate_on(double day_of_year);
/* The regime an hour later. draw: uniform in 0..1. A low draw makes it drier and a high one wetter,
 * so two different regimes that get the same draws sooner or later become the same one. */
Regime climate_next_regime(Regime now, const Climate *climate, float draw);
#endif
