/* bamboo: the culms of the groves, planted once from the map of the island. Each is a tapered tube
 * clamped in the ground, with leaves on its upper part, and sways as its own first way of bending
 * tells it: stiffness, mass and leaf area follow from its height and thickness. The wind of the
 * simulation pushes it, neighbours knock against each other. She and the bodies meet its collider.
 *
 * How a culm bends: at the share s of its length it is tipped by lean * s^2 (radians, from upright,
 * the way of the vector `lean`), so its axis is aside by height * lean * s^3 / 3. Everything along
 * a culm is a function of the height (bamboo_radius_m, bamboo_aside_m), so that it can be cut
 * anywhere. */
#ifndef BAMBOO_H
#define BAMBOO_H
#include <stdbool.h>
#include <stdint.h>

#include "biomes.h"
#include "colliders.h"
#include "must_check.h"
#include "wind.h"

#define BAMBOO_MAX 32768     /* culms; seed 7 has some 15 000 */
#define BAMBOO_TILE_M 8      /* culms lie in memory by tiles of this size, row after row */
#define BAMBOO_AWAKE_M 32.0f /* those farther from the centre than this stand still */
#define BAMBOO_TIP_RADIUS_M 0.005f
#define BAMBOO_KNOCKS 64 /* a power of two */

typedef struct { /* what does not change */
    float x_m, y_m, ground_m;
    float height_m, radius_m; /* at the ground */
    float leaf_from;          /* share of the height where its leaves begin; 1: a young shoot */
    uint32_t seed;
    ColliderId collider; /* COLLIDER_NONE: a shoot she can step over, or one out of season */
    /* what a blade changed */
    float cut_m;   /* so high its stump still stands; 0: it is whole */
    Vec3 cut_face; /* the way square to the cut, upwards */
    float paid_j;  /* what blades did to the piece that stands, and it still stands */
} BambooCulm;

#define BAMBOO_PART_STEPS 40
#define BAMBOO_PART_NODES 8 /* places of a part, evenly from its lower end to its upper one */

/* What was cut off: a chain of weights that bends like the culm it was. bamboo_fall.c moves it. */
typedef struct {
    BambooCulm culm; /* as it stood; its cut_m and cut_face are those of the part's lower end */
    float from, to;  /* shares of the height of that culm */
    Vec3 top_face;   /* where to < 1: square to the cut there, upwards */
    Vec2 lean, rate; /* as it was cut */
    /* Now and a step before, from the foot of the culm: so far from the middle of the world as a
     * grove is a float knows a place no better than its weight moves it in a short step. */
    Vec3 at[BAMBOO_PART_NODES], was[BAMBOO_PART_NODES];
    Vec3 vel[BAMBOO_PART_NODES];
    Vec3 bent[BAMBOO_PART_NODES]; /* at[i - 1] - 2 at[i] + at[i + 1] when nothing pulls at it */
    float kg[BAMBOO_PART_NODES], soft[BAMBOO_PART_NODES]; /* m/N against that */
    float long_m;                                         /* from one place to the next */
    bool on_stump, is_asleep;
    int32_t waits_steps; /* it still stands on its stump as if nothing had been */
    int32_t still_steps;
    Vec3 still_at[BAMBOO_PART_NODES];    /* where it was when it began to be still */
    ColliderId steps[BAMBOO_PART_STEPS]; /* what lies on the ground carries her feet */
    int32_t step_count;
} BambooPart;

/* So many cut parts at most, on their way down and lying; one more takes the place of the oldest.
 * It is as many as a minute of steady cutting makes, and each needs the card as much as the living
 * culm that it was. */
#define BAMBOO_PARTS 64

typedef enum { BAMBOO_KNOCK, BAMBOO_CUT, BAMBOO_NOTCH, BAMBOO_THUD } BambooBlow;

typedef struct { /* two culms that struck each other, and so on: for the sound */
    BambooBlow kind;
    Vec3 at_m;
    float speed_mps; /* of the one against the other */
    float radius_m;  /* the mean of the two there */
    uint32_t step;   /* Bamboo.step in which it was */
} BambooKnock;

typedef struct { /* all four belong to them */
    int32_t x0, x1, y0, y1;
} BambooTiles;

typedef struct {
    int32_t count;
    int32_t tiles_x, tiles_y;
    int32_t
        *first; /* of each tile, and one more: the culms of tile t are first[t] .. first[t + 1] */
    BambooCulm *culms;                        /* and all below: `count` of each */
    float *lean_x, *lean_y, *rate_x, *rate_y; /* rad, rad/s */
    float *rest_x, *rest_y;                   /* where it hangs in still air */
    float *spring;                            /* 1/s^2: the square of its angular frequency */
    float *push;                              /* rad/s^2 for each (m/s)^2 of wind at its crown */
    float *mobility; /* 1 / its moment of inertia about its foot, as it bends, 1/(kg m^2) */
    int32_t *near_first, *near; /* near[near_first[i] .. near_first[i + 1]]: neighbours above i */
    uint8_t *fallen; /* how thick the dead leaves lie, 0 .. 255: tiles_x * BAMBOO_TILE_M points in a
                      * row, one for each metre */
    bool shoots_stand; /* for some weeks of the year */
    BambooTiles awake; /* in the last step */
    uint32_t planted_hash;
    uint32_t step;
    uint32_t knocked; /* so many so far: the last one is knocks[(knocked - 1) % BAMBOO_KNOCKS] */
    BambooKnock knocks[BAMBOO_KNOCKS];
    BambooPart parts[BAMBOO_PARTS]; /* the last ones: part n is parts[n % BAMBOO_PARTS] */
    uint32_t parts_made;
    uint32_t cuts_hash; /* over all that blades did */
} Bamboo;

/* Nothing grows where there is no map; the shoots wait for bamboo_set_day. False, with a message,
 * when the memory is not there; then nothing is held. */
MUST_CHECK bool bamboo_plant(Bamboo *bamboo, MappedLand land, Colliders *colliders, uint32_t seed);
/* One more culm, whole, for a scene, that hangs over like `rest`; then once bamboo_settle. False
 * when there is no map or no room. Of the culm all but its collider is given. */
MUST_CHECK bool bamboo_add(Bamboo *bamboo, const BambooCulm *culm, Vec2 rest, Colliders *colliders);
void bamboo_settle(Bamboo *bamboo);
void bamboo_shutdown(Bamboo *bamboo); /* safe on a zeroed one */
/* The young shoots come in April and are gone in July. */
void bamboo_set_day(Bamboo *bamboo, Colliders *colliders, int32_t day_of_year);
void bamboo_step(Bamboo *bamboo, const WindField *wind, Vec2 centre_m, float dt_s);
uint32_t bamboo_hash(const Bamboo *bamboo);

typedef struct {        /* how a culm of a size answers to a push */
    float inertia_kgm2; /* about its foot, as it bends */
    float spring_per_s2;
    float push; /* as Bamboo.push */
} BambooBeam;
BambooBeam bamboo_beam(float height_m, float radius_m, float leaf_from);

typedef struct {
    int32_t from, to;
} BambooRun;
/* the culms of the tiles x0 .. x1 (inclusive, clipped) of one row lie one after the other */
BambooRun bamboo_run(const Bamboo *bamboo, int32_t row, int32_t x0, int32_t x1);

static inline bool bamboo_is_shoot(const BambooCulm *culm) {
    return culm->leaf_from >= 1;
}
static inline float bamboo_radius_m(const BambooCulm *culm, float up_m) {
    return culm->radius_m + (BAMBOO_TIP_RADIUS_M - culm->radius_m) * up_m / culm->height_m;
}
/* metres aside for each radian of lean */
static inline float bamboo_aside_m(float height_m, float up_m) {
    return up_m * up_m * up_m / (3 * height_m * height_m);
}
static inline int32_t bamboo_parts_count(const Bamboo *bamboo) {
    return bamboo->parts_made < BAMBOO_PARTS ? (int32_t)bamboo->parts_made : BAMBOO_PARTS;
}
static inline void bamboo_note(Bamboo *bamboo, BambooKnock knock) {
    knock.step = bamboo->step;
    bamboo->knocks[bamboo->knocked++ % BAMBOO_KNOCKS] = knock;
}
static inline Vec3 bamboo_foot(const BambooCulm *culm) {
    return (Vec3){ culm->x_m, culm->y_m, culm->ground_m };
}
static inline Vec3 bamboo_part_at(const BambooPart *part, int32_t node) {
    return vec3_add(bamboo_foot(&part->culm), part->at[node]);
}
/* from its foot: the axis of a culm at the share s of its length, as bamboo.glsl draws it (on_culm)
 */
Vec3 bamboo_axis(const BambooCulm *culm, Vec2 lean, float s);
/* N m^2: how hard it is to bend there; and kg of a metre of it, with leaves */
float bamboo_stiffness_nm2(const BambooCulm *culm, float s);
float bamboo_kg_per_m(const BambooCulm *culm, float s);
#endif
