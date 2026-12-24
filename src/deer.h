/* deer: a herd of sika deer. They graze with one of them always on the watch, move on, lift their
 * heads and listen. Each has its own eyes, ears and nose (senses.h) and grows certain or calms
 * down by itself; what one of them does the others see. In a fright they run together to where
 * they feel safe, look back, and come home when nothing is left to fear.
 *
 * Nobody can hurt them: where a blade would come, they leap away. They are solid to stones by two
 * balls each in the pool of bodies, and to her by deer_keep_out. */
#ifndef DEER_H
#define DEER_H
#include <stdbool.h>
#include <stdint.h>

#include "biomes.h"
#include "bodies.h"
#include "clock.h"
#include "deer_gait.h"
#include "grass_bodies.h"
#include "rng.h"
#include "senses.h"
#include "steering.h"
#include "wind.h"
#include "world.h"

#define DEER_MAX 8
#define DEER_BALLS 2 /* chest and haunches */

/* As part of the distances at which wild deer look up, leave and flee. A taste: at 1 they are gone
 * before they come into the picture of the world view, which shows 7 m to each side of her. These
 * live beside a village and are used to people. */
#define DEER_WARINESS 0.45f

/* how certain it is that something is there, as it decides by it */
#define DEER_LOOKS_UP_AT 0.25f
#define DEER_LEAVES_AT 0.57f
#define DEER_FLEES_AT 1.0f

typedef enum { DEER_HIND, DEER_STAG, DEER_FAWN, DEER_KINDS } DeerKind;
typedef enum {
    DEER_GRAZES,
    DEER_WALKS,   /* to its place in the herd */
    DEER_LISTENS, /* head up, as one does now and then */
    DEER_WATCHES, /* something is there: it stares, ears forward */
    DEER_LEAVES,  /* and is too near: away from it, not yet in a hurry */
    DEER_FLEES,
    DEER_LOOKS_BACK, /* it has run far enough */
    DEER_PARADES
} DeerMood;

typedef struct {
    float shoulder_m, mass_kg;
    float runs_mps;
} DeerBuild;
extern const DeerBuild DEER_BUILD[DEER_KINDS];

typedef struct {
    DeerKind kind;
    float shy;      /* about 1: how quickly it takes fright */
    Entity body;    /* its place on the ground */
    Stepper walker; /* which way it faces and how fast it goes */
    DeerMood mood;
    float mood_s;  /* so long it has been in it */
    float until_s; /* and so long it stays, if nothing happens */
    float alarm;   /* 0 .. DEER_ALARM_MOST */
    Vec2 feared_m; /* where it believes the danger to be */
    Vec2 goal_m;
    float look_rad; /* where it looks when it only listens */
    float leap_s;   /* to its next leap in flight */
    DeerGait gait;
    BodyId balls[DEER_BALLS];
} Deer;

typedef struct {
    Deer deer[DEER_MAX];
    int32_t count;
    Rng rng;
    Vec2 home_m;      /* the middle of where they live */
    Vec2 pasture_m;   /* where they graze now */
    Vec2 refuge_m;    /* where they run to */
    float pasture_s;  /* so long they still stay there */
    float calm_s;     /* so long none of them has been afraid */
    bool is_away;     /* they have fled from home */
    float parade_mps; /* see deer_parade; below 0: they are free */
    Vec2 parade_m[2];
} DeerHerd;

typedef struct { /* what a step reads of the rest of the world; borrowed */
    MappedLand land;
    const Colliders *colliders;
    const WindField *wind;
    const Entity *her; /* NULL: nobody is there */
    bool she_cuts;     /* her sword is on its way */
    bool she_strikes;  /* and has just met something hard */
    float daylight;    /* 0 night .. 1 */
    float dt_s;
} DeerSurroundings;

void deer_init(DeerHerd *herd, uint32_t seed); /* none */
/* `count` of them at home round home_m: the first a hind, then a stag, a fawn, and hinds. Those
 * that were there before are gone. */
void deer_settle(DeerHerd *herd, Bodies *bodies, MappedLand land, Vec2 home_m, int32_t count);
/* On the island: the meadow beside a wood that is nearest to `near_m`, but not in sight of it;
 * `near_m` itself on land without one. */
Vec2 deer_home_near(MappedLand land, Vec2 near_m);
/* They notice, decide and move. Before bodies_step: their bodies are carried along. */
void deer_step(DeerHerd *herd, Bodies *bodies, const DeerSurroundings *around);
/* For a scene that shows them: tame, side by side, to and fro between the two places at this speed;
 * at 0 they stand in a row from the first one on, looking the way of the second. */
void deer_parade(DeerHerd *herd, MappedLand land, Vec2 from_m, Vec2 to_m, float speed_mps);
void deer_run_free(DeerHerd *herd);
/* Whoever walks into one is kept out, after its own step. */
void deer_keep_out(const DeerHerd *herd, Entity *walker);
/* all of them are as afraid of something there as they can be: for scenes and tests */
void deer_frighten(DeerHerd *herd, Vec2 from_m);
float deer_daylight(float ground_lux); /* 0 a dark night .. 1: how well it sees in this light */
uint32_t deer_hash(const DeerHerd *herd);

#define DEER_GRASS_PARTS (DEER_MAX * HOOF_COUNT)
/* their legs and the hooves that are down, for grass_step_bodies; how many of each */
int32_t deer_legs_in_grass(const DeerHerd *herd, BodyProxy out_legs[DEER_GRASS_PARTS]);
int32_t deer_treads(const DeerHerd *herd, GrassTread out_treads[DEER_GRASS_PARTS]);
#endif
