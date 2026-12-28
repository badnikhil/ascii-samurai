/* storm: lightning. While the weather is a storm a bolt comes down a few times a minute, and more
 * often one stays inside the clouds. Here is where and when; its light is in look_storm.h, its
 * thunder in thunder.h, what it does to the world in sim_storm.h.
 *
 * What a bolt strikes: its tip comes down over a place by chance, and jumps to the first thing that
 * is within STRIKES_FROM_M of it, as if a ball of that radius sank onto the land (lightning
 * protection calls it the rolling sphere). So a tall thing draws the bolts from round about, the
 * farther the taller it is, and on open ground a bolt goes where it happens to be. */
#ifndef STORM_H
#define STORM_H
#include <stdbool.h>
#include <stdint.h>

#include "climate.h"
#include "rng.h"
#include "shock.h"
#include "terrain.h"
#include "trees.h"

#define STRIKES_KEPT 8 /* the thunder of the farthest is heard for a quarter of a minute */
#define STRIKE_NO_TREE (-1)

typedef enum {
    STRUCK_GROUND, /* or water */
    STRUCK_TREE,   /* of Trees.items */
    STRUCK_ROOF,   /* the ridge of one of Village.houses */
    STRUCK_BANNER  /* the pole of one of Village.hangings */
} StruckKind;

typedef struct {
    Vec3 cloud, foot;   /* the bolt comes out of the cloud here and strikes there */
    Vec3 cloud_end;     /* inside the cloud its channel goes on for kilometres, to here */
    bool is_in_cloud;   /* nothing of it comes down */
    StruckKind what;
    int32_t number;     /* which tree, house or banner */
    bool is_aimed;      /* at a blade that is held up; it is straighter, for it is seen near by */
    float bends;        /* 1: as they do */
    uint32_t shape;     /* a number of its own, for its bends and branches */
    float age_s;
} Strike;

typedef struct { /* zeroed but for the rng: none yet */
    Rng rng;
    Strike strikes[STRIKES_KEPT];
    uint32_t count; /* so many so far: the last is strikes[(count - 1) % STRIKES_KEPT] */
    bool waits_for_orders;      /* none comes by itself */
    float bolt_in_s, glow_in_s; /* until the next one that comes down, that stays in the clouds */
    int32_t scorched_tree;      /* struck last, or STRIKE_NO_TREE */
    float scorched_s;           /* since then */
    Shock thunder;              /* the push of the last thunder that reached her */
} Storm;

typedef struct {
    Regime regime;
    const Terrain *terrain;
    const Trees *trees;
    const Village *village;
    const Vec2 *living; /* people and animals, she is the first: none is struck */
    int32_t living_count;
    Vec2 centre_m; /* she */
} StormAround;

void storm_init(Storm *storm, uint32_t seed);
void storm_step(Storm *storm, const StormAround *around, float dt_s);
/* one comes down now, over that place */
void storm_strike(Storm *storm, const StormAround *around, Vec2 over_m);
/* one comes down now where she points: to the tallest thing that way (unit) within reach of her, or
 * to the ground ahead */
void storm_send(Storm *storm, const StormAround *around, Vec2 way);
/* one comes down now to that very place, straighter than the others: it is seen from near by */
void storm_strike_at(Storm *storm, Vec3 foot);
/* one stays inside the clouds over there */
void storm_glow(Storm *storm, Vec2 at_m);
/* the same, and its channel runs that way (unit): the thunder rolls away */
void storm_glow_away(Storm *storm, Vec2 at_m, Vec2 way);
/* the last one; NULL: none so far */
const Strike *storm_last(const Storm *storm);
/* the thunder from that place of a strike reaches an ear so far off in this step */
bool strike_is_heard(const Strike *strike, float far_m, float dt_s);
uint32_t storm_hash(uint32_t hash, const Storm *storm); /* before the first strike: `hash` itself */
#endif
