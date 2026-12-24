/* clippings: the tops of grass that a blade has cut off. Each is a thin rod with the push of the
 * blade in it: it turns end over end, the air slows it and the wind takes it along, and once it
 * lies on the ground it stays there and dries. The newest take the place of the oldest. */
#ifndef CLIPPINGS_H
#define CLIPPINGS_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "must_check.h"
#include "terrain.h"
#include "vec.h"
#include "wind.h"

/* ponytail: some 88 blows through tall grass; older litter is gone. A mown field that stays needs a
 * share of litter in each ground cell */
#define CLIPPINGS_MAX 8192
/* long enough for the picture to let the light on it and what is too much of a heap fade */
#define CLIPPING_SETTLES_S 6.0f

typedef struct {
    Vec3 at; /* its middle */
    Vec3 vel_mps;
    Vec3 way;        /* unit, from the cut end to the tip */
    Vec3 spin_rad_s; /* at right angles to it */
    float length_m;
    float cut_day; /* clock_calendar_day */
    float down_s;  /* since it came down, up to CLIPPING_SETTLES_S; 0 in the air */
} Clipping;

typedef struct {
    Clipping *pieces; /* owned; piece n since the start is pieces[n % CLIPPINGS_MAX] */
    uint32_t made;
    uint32_t first_awake; /* all before this one have settled */
} Clippings;

MUST_CHECK bool clippings_init(Clippings *clippings); /* false, with a message: out of memory */
void clippings_shutdown(Clippings *clippings);        /* safe on a zeroed one, and twice */
void clippings_add(Clippings *clippings, const Clipping *piece);
void clippings_step(Clippings *clippings, const WindField *wind, const Terrain *terrain,
                    float dt_s);
uint32_t clippings_hash(const Clippings *clippings);

static inline uint32_t clippings_count(const Clippings *clippings) {
    return clippings->made < CLIPPINGS_MAX ? clippings->made : CLIPPINGS_MAX;
}

/* A rod that is struck at its end goes on with a quarter of that end's speed and turns so fast that
 * the end keeps up with what struck it. */
#define CLIPPING_KICK 0.25f
/* what of the energy m u^2 that takes: 1/2 J u with the push J = m u / 4 */
#define CLIPPING_KICK_ENERGY 0.125f
void clipping_strike(Clipping *piece, Vec3 blade_mps);

/* 0 fresh .. 1 hay. Mown grass loses most of its water within two or three fair days */
#define CLIPPING_DRIES_DAYS 1.0f
static inline float clipping_dryness(const Clipping *piece, double calendar_day) {
    const float days = (float)(calendar_day - (double)piece->cut_day);
    return days > 0 ? 1 - expf(-days / CLIPPING_DRIES_DAYS) : 0;
}

/* where it was before_s seconds before the last step ended */
static inline Vec3 clipping_at(const Clipping *piece, float before_s) {
    return piece->down_s > 0 ? piece->at
                             : vec3_sub(piece->at, vec3_scale(piece->vel_mps, before_s));
}

static inline Vec3 clipping_way(const Clipping *piece, float before_s) {
    const Vec3 turns = vec3_cross(piece->spin_rad_s, piece->way);
    return vec3_norm(vec3_sub(piece->way, vec3_scale(turns, before_s)));
}
#endif
