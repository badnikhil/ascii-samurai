/* shards: what a jar of clay breaks into, and how the pieces fall, skitter, rock and come to rest.
 *
 * Cracks run out from the place of the blow like the spokes of a wheel, and rings cross them, ever
 * wider apart. New surface costs energy (SHARDS_CRACK_J_PER_M2), so a harder blow leaves more and
 * smaller shards. Each is one stiff piece of the wall. The pool of bodies.h has only balls and
 * upright capsules, which can neither rock nor lie flat, so shards have a step of their own: their
 * corners meet the ground, solid things and feet. They do not meet each other. */
#ifndef SHARDS_H
#define SHARDS_H
#include "colliders.h"
#include "skeleton.h"
#include "terrain.h"
#include "village.h"

#define SHARDS_MAX 320 /* one more takes the place of the oldest */
#define SHARD_CORNERS 9
#define SHARDS_KG_PER_M3 2000.0f /* earthenware; from memory */
#define SHARDS_CRACK_J_PER_M2 50.0f /* to part fired clay; from memory: tens of J/m^2 */
#define SHARDS_FEET 2

typedef struct {
    /* along its own axes from its middle: four corners of the outside, above left and right, below
     * left and right; the same of the inside; and where the outside bulges most */
    Vec3 corner[SHARD_CORNERS];
    Vec3 turns[3]; /* the inverse of its moments of inertia */
    float mass_kg, reach_m;
    float glaze; /* VillageFace.glow of its outside */
    uint32_t seed;
    Vec3 at, was_at; /* its middle, from Shards.origin */
    BodyAxes axes, was_axes;
    Vec3 vel_mps, momentum; /* the second of its turning, kg m^2 / s */
    int32_t still_steps;
    bool is_asleep;
} Shard;

typedef struct { /* of one step: the hardest landing and how much momentum all of them had */
    Vec3 at_m;
    float hardest_ns, all_ns;
} ShardsLanding;

typedef struct Shards { /* zeroed: none */
    Vec3 origin;
    Shard all[SHARDS_MAX];
    uint32_t made;
    ShardsLanding lands;
} Shards;

typedef struct { /* a blow on a jar that stands with its middle at `middle` */
    const VillageProp *what;
    Vec3 middle, at; /* in the world */
    Vec3 way;        /* unit: the way of the blow */
    float energy_j;
    float water_m; /* so high the water stands in it: it pushes the wall out; 0: dry */
} ShardsBlow;

typedef struct { /* a foot that may kick them; a zeroed one is not there */
    Vec3 at, mps;
    float radius_m;
} ShardsFoot;

typedef struct {
    const Terrain *terrain;
    const Colliders *colliders;
    ShardsFoot feet[SHARDS_FEET];
} ShardsAround;

/* returns how many there are of it */
int32_t shards_break(Shards *shards, const ShardsBlow *blow);
void shards_step(Shards *shards, const ShardsAround *around, float dt_s);
uint32_t shards_hash(uint32_t hash, const Shards *shards); /* `hash` itself while there are none */

static inline int32_t shards_count(const Shards *shards) {
    return shards->made < SHARDS_MAX ? (int32_t)shards->made : SHARDS_MAX;
}
#endif
