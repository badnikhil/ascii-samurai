/* snow: what falls when it is cold, and what of it lies. How much lies at a place is worked out
 * from a few numbers for the whole island and the place itself: four amounts, for ground that
 * faces the winter sun not at all, half, as level ground does and half as much again, each fed by
 * the same fall and thawed by the air and by its own share of the sun; and on top of them what
 * roofs keep off, what walls shade and where the wind has piled it. So all of the island has its
 * snow without a cell being stepped, and a calendar that leaps has the snow of that day: it is
 * then worked out hour by hour from the weather of the weeks before.
 *
 * It goes by the calendar, as the weather does: an hour of snowfall is a minute of play.
 *
 * Her feet leave prints in it, which fill again with what falls and drifts. */
#ifndef SNOW_H
#define SNOW_H
#include <stdbool.h>
#include <stdint.h>

#include "atmosphere.h"
#include "clock.h"
#include "fire.h"
#include "hero_gait.h"
#include "must_check.h"
#include "rain.h"
#include "sky_light.h"
#include "terrain.h"
#include "village.h"

#define SNOW_SUNS 4         /* the amounts, SNOW_SUN_STEP of the level ground's sun apart */
#define SNOW_SUN_STEP 0.5f  /* the same three in snow.glsl */
#define SNOW_SUN_NORTH 0.8f /* the way to the sun of a winter day: due south, so high */
#define SNOW_SUN_UP 0.6f
#define SNOW_MOST_MM_H 20 /* what may be asked for, as water */
#define SNOW_COLDEST_C -30
#define SNOW_PRINTS 512 /* a power of two; 350 m of her way */
#define SNOW_SHELTER_CELLS 256
#define SNOW_SHELTER_CELL_M 0.5f
#define SNOW_AS_IT_FELL 128
#define SNOW_PILE_MOST_M 1.0f

typedef struct {
    Vec3 at; /* the ground under her ankle as she stood */
    float heading_rad;
    float deep_m;          /* as it was trodden */
    float back_m, front_m; /* so far beyond heel and toes the foot came in and was drawn out */
    double filled_m;       /* Snow.filled_m then */
    uint32_t came, left;   /* Snow.treads when the foot stood and when it was out; 0: not yet */
} SnowPrint;

typedef struct { /* of a cell round the houses, as uShelter in snow.glsl has it */
    uint8_t open, sun; /* 0 none .. 255 as in the open */
    uint8_t ground;    /* 0 melted .. SNOW_AS_IT_FELL .. 255 SNOW_PILE_MOST_M more on top */
    uint8_t roof;      /* 0 bare .. 255 all that fell on the roof over it */
} SnowShelter;

typedef struct { /* the same two in full: what has moved since it fell (snow_moved.h) */
    float ground;    /* -1 melted .. 0 as it fell; above 0: metres on top */
    float roof_bare; /* 0 .. 1 */
} SnowMoved;

typedef struct {
    float rate_mm_h; /* what falls as snow, as water */
    float wetness;   /* of the flakes: 0 fine and dry .. 1 large and wet */
    float lying_mm[SNOW_SUNS]; /* as water, the shadiest first; never more in a sunnier one */
    float kg_per_m3;           /* of what lies: light when new, it settles */
    float drifted;             /* 0 as it fell .. 1 blown into drifts */
    double filled_m;           /* so much would have come into a hole since the start */
    float on_her_mm;           /* on her head and shoulders; for the picture alone, as the next: */
    float on_horse_mm;         /* and on the back of the horse */
    float shakes_mm_s;         /* so much of it falls off her now, in real seconds */
    float stood_s, shaken_s;   /* she stands so long; she still shakes herself so long */

    double calendar_day; /* the moment all this stands at */
    bool has_begun;
    uint32_t begins; /* so often: whoever keeps snow of his own begins anew with it */

    SnowPrint prints[SNOW_PRINTS];
    uint32_t trodden; /* so many so far: the last one is prints[(trodden - 1) % SNOW_PRINTS] */
    uint32_t treads;              /* simulation steps in which snow_tread was called */
    uint32_t foot_in[SIDE_COUNT]; /* `trodden` when the print her foot is in was made; 0: none */
    bool foot_lifts[SIDE_COUNT];  /* the foot is on its way out of that print */

    /* What stands round the village or the house of a scene; follows from them. */
    SnowShelter *shelter; /* owned; SNOW_SHELTER_CELLS squared, from its south-west corner on */
    SnowMoved *moved;     /* owned; for each of these cells */
    uint32_t shelter_changes; /* what of the two above has been changed, so often */
    Vec2 shelter_from_m;
    uint32_t shelter_key; /* 0: nothing stands anywhere */
} Snow;

typedef struct {
    const Atmosphere *air;
    const SkyLight *sky;
    const Terrain *terrain;
    const Rain *rain; /* for its covers */
    const Village *village;
    const Fires *fires; /* where no house stands the map lies round the first of them */
    const SimClock *clock;
} SnowAround;

MUST_CHECK bool snow_init(Snow *snow);
void snow_shutdown(Snow *snow);
void snow_step(Snow *snow, const SnowAround *around);
/* the weather has been set: the snow of that weather lies there at once */
void snow_settle(Snow *snow);
/* hours of the calendar in this step; while it is held still, as in a take, those of the usual
 * pace */
float snow_hours(const SimClock *clock);
/* her feet press and plough the snow wherever they are below its surface, and she shakes off what
 * lies on her as she sets out, and the sooner the faster she is */
void snow_tread(Snow *snow, const Terrain *terrain, const HeroGait *gait, float goes_mps);
/* a hoof has come down there: a round hole, down to the ground */
void snow_tread_hoof(Snow *snow, const Terrain *terrain, Vec2 at_m, float heading_rad);
/* it lies on the back of the horse, and a trot shakes it off */
void snow_on_horse(Snow *snow, float goes_mps, const SimClock *clock);
uint32_t snow_hash(const Snow *snow);

static inline bool snow_lies(const Snow *snow) {
    return snow->lying_mm[0] > 0;
}

/* how deep it lies on the ground there */
float snow_depth_m(const Snow *snow, const Terrain *terrain, Vec2 at_m);
/* in the open, by the sun that a place has against that of level ground */
float snow_open_depth_m(const Snow *snow, float sun);
/* how deep a print still is */
float snow_print_deep_m(const Snow *snow, const SnowPrint *print);
#endif
