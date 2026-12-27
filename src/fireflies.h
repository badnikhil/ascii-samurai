/* fireflies: the genji firefly on warm evenings of early summer. The males fly slowly over the
 * grass and near water and flash every two seconds; each sees the flashes round it and hurries a
 * little, so that a group falls into step. The wind carries them, a strong one sends them to the
 * tips of the grass, in the rain there are none, and whoever runs through scatters them. Out of
 * their season and hours there is nothing to work out. They read the world and change nothing in
 * it.
 *
 * They live in a square round her that repeats itself: one that she leaves behind has its next
 * home ahead of her, beyond the picture, and every home is fixed by the seed and its place. */
#ifndef FIREFLIES_H
#define FIREFLIES_H
#include <stdbool.h>
#include <stdint.h>

#include "atmosphere.h"
#include "biomes.h"
#include "clock.h"
#include "colliders.h"
#include "grass.h"
#include "grass_fire.h"
#include "koi.h"
#include "rng.h"
#include "sky_light.h"
#include "terrain.h"
#include "vec.h"
#include "wind.h"

#define FIREFLIES_MAX 600
#define FIREFLIES_BOX_M 40.0f   /* a side of the square */
#define FIREFLIES_SIGHT_CELLS 8 /* they see the flashes of their cell and of those round it */

typedef struct {
    Vec3 now, prev; /* prev: one step ago, for the picture between two steps */
    Vec3 mps;
    Vec2 home_m;
    int32_t home_ix, home_iy; /* which of the repeated squares it lives in */
    float liking;             /* 0..1: how good its home is */
    float luck;               /* it is out when the evening is good for so many */
    float out;                /* 0 hidden in the grass .. 1 out and flashing */
    float phase;              /* 0 the start of a flash .. 1 the next */
    float period_s;           /* until the next one, by itself */
    float glow, prev_glow;    /* 0 dark .. 1 the height of a flash */
    float turn_rad;           /* the way it flies */
    float up_m;               /* the height over the ground that it keeps to */
    float left_s;             /* until it lands or takes off */
    float startled_s;         /* above 0: it flees, and shows no light */
    bool flies, is_female;
} Firefly;

typedef struct {
    uint32_t seed;
    Rng rng;
    bool is_placed;    /* false: none has a home yet */
    int32_t out_count; /* those that are not hidden */
    float share;       /* 0..1: how good the evening is */
    Firefly fly[FIREFLIES_MAX];
    float flashes[FIREFLIES_SIGHT_CELLS * FIREFLIES_SIGHT_CELLS]; /* begun in the last step */
} Fireflies;

typedef struct { /* what they notice, borrowed for a step */
    Vec2 centre_m;
    bool has_her;
    Vec2 her_mps;
    const SimClock *clock;
    const SkyLight *sky;
    const Atmosphere *air;
    const WindField *wind;
    MappedLand land;
    const Grass *grass;
    const KoiPond *pond;        /* water that the map does not know */
    const GrassFire *fire;      /* they flee its flames */
    const Colliders *colliders; /* what they fly round; NULL: nothing */
} FirefliesAround;

void fireflies_init(Fireflies *flies, uint32_t seed);
void fireflies_step(Fireflies *flies, const FirefliesAround *around, float dt_s);
uint32_t fireflies_hash(const Fireflies *flies);

/* how many are out by the season, the hour, the light and the weather: 0 none .. 1 a good evening
 */
float fireflies_share(const SimClock *clock, const SkyLight *sky, const Atmosphere *air);
/* how well they can fly in the mean wind: 1 still .. 0 they sit */
float fireflies_calm(Vec2 wind_10m_mps);
/* 0 no two flash together .. 1 all at once, of those of the males that are out (length of the
 * mean of their phases as points of a circle) */
float fireflies_order(const Fireflies *flies);
#endif
