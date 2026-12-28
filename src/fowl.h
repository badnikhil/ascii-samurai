/* fowl: the birds that one sees: a flock of sparrows in the village, two pairs of crows on its
 * ridges and pines, a heron at the lake. (birds.h are the songs that are only heard.)
 *
 * Each bird is a small body in the air: it asks for a velocity, and its wings give what their
 * power, the pull of the earth and the drag allow. So it beats its wings to climb, glides when it
 * sinks, leans into a turn and spreads its wings to land. A flock decides together what to do; its
 * birds keep apart, go the same way and stay together (Reynolds 1987).
 *
 * Whoever comes near, steel, arrows, thunder, the bell, a falling tree and fire put them up. Nothing ever
 * hits one: they see an arrow's way before it flies, and are gone.
 *
 *   fowl.c         the flocks: settling, stepping, the sum of their state
 *   fowl_mind.c    what they fear and what they do next
 *   fowl_fly.c     one bird in the air, and landing
 *   fowl_ground.c  one bird on its feet: hopping, pecking, calling, fishing
 *   fowl_places.c  where they can sit, feed and fish; what stands in their way */
#ifndef FOWL_H
#define FOWL_H
#include <stdbool.h>
#include <stdint.h>

#include "biomes.h"
#include "colliders.h"
#include "flames.h"
#include "rng.h"
#include "temple_bell.h"
#include "trees.h"
#include "vec.h"
#include "village.h"

#define FOWL_MAX 32
#define FOWL_FLOCKS_MAX 6
#define FOWL_ROOSTS_MAX 160
#define FOWL_GROUNDS_MAX 6
#define FOWL_SHALLOWS_MAX 24
#define FOWL_THREATS_MAX 48
#define FOWL_NOWHERE (-1)

typedef enum { FOWL_SPARROW, FOWL_CROW, FOWL_HERON, FOWL_KINDS } FowlKind;

typedef struct {
    float body_m;       /* from its feet up to the middle of its body */
    float cruise_mps;
    float climbs_mps;   /* what the power of its wings lifts it by, over what the air takes */
    float glides;       /* so many metres on for each one down */
    float pulls_mps2;   /* the most it can turn or brake */
    float answers_s;    /* so soon it has the velocity it asks for */
    float beats_hz;
    float shy_m;        /* somebody who walks may come so near */
    float apart_m;      /* on a ridge */
    float leaps_mps;    /* off its feet */
} FowlBuild;
extern const FowlBuild FOWL_BUILD[FOWL_KINDS];

typedef enum { ROOST_RIDGE, ROOST_FENCE, ROOST_POST, ROOST_CROWN, ROOST_EAVES } RoostKind;

typedef struct { /* a line on which they sit; a point when both ends are one */
    RoostKind kind;
    Vec3 from, to;
    Vec3 way_in;      /* unit: from there it is free */
    int32_t house, tree; /* on which; or FOWL_NOWHERE */
    ColliderId stands;   /* what has to stand for it, or COLLIDER_NONE */
} FowlRoost;

typedef struct { /* all that the picture shows of how it holds itself */
    Vec3 at;                         /* its feet; in the air as if it stood */
    float heading_rad, pitch_rad, bank_rad;
    float beat_rad, beats;           /* where its wings are in their beat; how wide it is, 0..1 */
    float open;                      /* its wings: 0 folded .. 1 */
    float flares;                    /* 0..1: it lands, tail and wings wide */
    float legs;                      /* 0 it stands .. 1 they are drawn up, or trail */
    float reaches;                   /* its bill: 0 .. 1 at the ground or in the water */
    float neck;                      /* 0 drawn in .. 1 long */
    float look_rad;                  /* its head against its body */
    float walks_rad;                 /* a heron's steps */
} FowlPose;

typedef struct {
    FowlKind kind;
    int32_t flock, place; /* which of them; its number in the flock */
    FowlPose now, was;    /* was: a step ago */
    Vec3 mps;
    bool sits;
    Vec3 seat;            /* where it sits or is on its way to land */
    bool goes;            /* it takes off, */
    float waits_s;        /* in so long */
    float does_s, until_s; /* what it does on its feet: since when, for how long */
    int32_t does;         /* fowl_ground.c */
    Vec3 hops_from;
    float effort;         /* 0..1 of the power of its wings */
    uint32_t own;         /* a number of its own */
    uint32_t started, called; /* so many times it took off, and called: for the sound */
} Fowl;

typedef enum {
    FLOCK_FEEDS,  /* on the ground, or a heron in the shallows */
    FLOCK_ROOSTS,
    FLOCK_BURSTS, /* up and away */
    FLOCK_WHEELS, /* once round */
    FLOCK_CIRCLES, /* over a fire */
    FLOCK_COMES_DOWN
} FlockMood;

typedef struct {
    FowlKind kind;
    Rng rng; /* its own: what one flock does changes nothing for another */
    int32_t first, count; /* of Fowls.all */
    FlockMood mood;
    float mood_s, until_s;
    bool to_ground;        /* it comes down to a ground, not to a roost */
    int32_t ground, roost; /* where it is or goes to; a heron's ground is a shallow */
    Vec3 feared;           /* what put it up */
    Vec3 middle;           /* of its birds */
    Vec2 round;            /* the middle of its wheel, */
    float round_m, round_z; /* how wide and how high that is, */
    float side;             /* 1 or -1: which way round, */
    float gone_rad;         /* and how far round it is */
} FowlFlock;

typedef struct {
    Vec3 at, mps;
    float shyness;  /* against somebody who walks up to them */
    float within_m; /* and on top of that everything so near leaves */
    bool is_shot;   /* an arrow, or where one is aimed: they leave its way, not its place */
} FowlThreat;

typedef struct Fowls { /* zeroed: there are none */
    Rng rng; /* while they settle */
    Fowl all[FOWL_MAX];
    int32_t count;
    FowlFlock flocks[FOWL_FLOCKS_MAX];
    int32_t flock_count;
    FowlRoost roosts[FOWL_ROOSTS_MAX];
    int32_t roost_count;
    Vec3 grounds[FOWL_GROUNDS_MAX];
    int32_t ground_count;
    Vec3 shallows[FOWL_SHALLOWS_MAX]; /* the bed there */
    int32_t shallow_count;
    float water_m; /* the level over them */
    uint32_t struck; /* so many times a bill went into the water; */
    Vec3 struck_at;  /* the last one */
} Fowls;

typedef struct { /* what a step reads of the world; borrowed */
    MappedLand land;
    const Village *village;
    const TempleBell *bell;
    const Trees *trees;
    const Grass *grass;
    const Colliders *colliders;
    const struct RoofFires *roofs;
    Flames flames;
    const FowlThreat *threats;
    int32_t threat_count;
    Vec3 her;
    float sun_up, rain_mm_h;
    float dt_s;
} FowlSurroundings;

/* once everything solid is there; on land without a village there are none */
void fowls_settle(Fowls *fowls, const FowlSurroundings *around, uint32_t seed);
void fowls_step(Fowls *fowls, const FowlSurroundings *around);
uint32_t fowls_hash(uint32_t hash, const Fowls *fowls); /* `hash` itself when there are none */

/* between the files of the birds */
void fowl_find_places(Fowls *fowls, const FowlSurroundings *around);
/* the top of what stands there: a roof, a crown, the ground; but: a tree that does not count */
float fowl_top_m(const FowlSurroundings *around, Vec2 at, int32_t but);
/* out of roofs, walls and trunks, and the velocity with it; was: a step ago */
void fowl_keep_out(const FowlSurroundings *around, Vec3 was, Vec3 *at, Vec3 *mps);
bool fowl_roost_holds(const FowlRoost *roost, const FowlSurroundings *around);
/* where the place-th of so many sits on it, now: a crown sways */
Vec3 fowl_seat_on(const FowlRoost *roost, const Fowl *bird, int32_t many,
                  const FowlSurroundings *around);
void fowl_think(Fowls *fowls, FowlFlock *flock, const FowlSurroundings *around);
void fowl_fly(Fowls *fowls, const FowlFlock *flock, Fowl *bird, const FowlSurroundings *around);
void fowl_take_off(Fowl *bird, const FowlFlock *flock);
void fowl_on_feet(Fowls *fowls, FowlFlock *flock, Fowl *bird,
                  const FowlSurroundings *around);

static inline float fowl_own(const Fowl *bird, uint32_t salt) { /* 0..1, always the same */
    return unit_from_u32(hash_u32(bird->own ^ salt));
}
static inline float fowl_ease(float at, float to, float per_s, float dt_s) {
    return lerpf(at, to, 1 - expf(-per_s * dt_s));
}
#endif
