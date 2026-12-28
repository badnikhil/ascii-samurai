/* arrows: every arrow that has left her bow: in the air, stuck in something, or on the ground.
 * This file knows how one flies and how deep it goes; what it meets on its way is sim_arrows.c.
 *
 * In the air gravity pulls it and the air slows it, by the square of its speed against the wind.
 * Its feathers turn it to where it goes. An arrow is given by its tip and the way it points. */
#ifndef ARROWS_H
#define ARROWS_H
#include <stdbool.h>
#include <stdint.h>

#include "colliders.h"
#include "vec.h"

#define ARROWS_MAX 32 /* one more takes the place of the oldest */
#define ARROW_KNOCKS 8
#define ARROW_PASSES 32
#define ARROW_HOLES 8
#define ARROW_LONG_M 0.95f
#define ARROW_KG 0.028f
#define ARROW_BURNS_S 14.0f /* a rag with oil round its tip */

typedef enum {
    ARROW_NONE,
    ARROW_FLIES,
    ARROW_TUMBLES, /* it has glanced off, or what held it is gone */
    ARROW_STICKS,
    ARROW_LIES,
    ARROW_SINKS /* in water */
} ArrowState;

typedef struct {
    ArrowState state;
    Vec3 tip, was_tip; /* metres in the world; was: a step ago */
    Vec3 way, was_way; /* unit: from its feathers to its tip */
    Vec3 mps;
    Vec3 spins;    /* rad/s, as in rotation.h, while it tumbles */
    float state_s; /* so long it is in this state */
    float burns_s; /* so long its tip still burns; 0: it does not */
    float quivers; /* how far its end swung as it struck, m; it dies away with state_s */
    int32_t prop;  /* that it sticks in, of Village.props; -1: none */
    ColliderId in; /* the same of other solid things, or COLLIDER_NONE */
    int32_t piece; /* the same of Wood.pieces; -1: none */
    Vec3 piece_at; /* where that piece was then, in the world */
} Arrow;

typedef enum {
    ARROW_IN_WOOD,
    ARROW_IN_STRAW,
    ARROW_IN_SOIL,
    ARROW_OFF_STONE,
    ARROW_THROUGH_PAPER,
    ARROW_CUTS_CORD,
    ARROW_IN_WATER
} ArrowMeets;

typedef struct { /* for the sound and the sparks */
    ArrowMeets what;
    Vec3 at, away; /* away: unit, back out of what it met */
    float energy_j;
    uint32_t step; /* of the clock */
} ArrowKnock;

typedef struct { /* one step of a flight, for the picture: its trail, and cloth on its way */
    Vec3 from, to;
    bool burns;
    uint32_t step; /* of the clock */
} ArrowPass;

typedef struct { /* torn into the paper of a wall */
    Vec3 at, out; /* out: unit, towards the yard */
} ArrowHole;

typedef struct Arrows { /* zeroed: none */
    Arrow all[ARROWS_MAX];
    uint32_t shot;   /* so many so far: the next is all[shot % ARROWS_MAX] */
    int32_t flying;  /* that move now */
    int32_t burning; /* tips that burn now */
    ArrowKnock knocks[ARROW_KNOCKS];
    uint32_t knocked;
    ArrowPass passes[ARROW_PASSES];
    uint32_t passed;
    ArrowHole holes[ARROW_HOLES];
    uint32_t torn;
} Arrows;

float arrow_energy_j(const Arrow *arrow);
/* one step in the air; wind_mps: at its height */
void arrow_fly(Arrow *arrow, Vec2 wind_mps, float dt_s);
/* The way to shoot from `from` so that it comes through `to` in a steady wind; false: too far. */
bool arrow_aim(Vec3 from, Vec3 to, float mps, Vec2 wind_mps, Vec3 *out_way);
/* How deep its energy drives it in, m. kg_per_m3: how dense the wood is. */
float arrow_deep_in_wood_m(float energy_j, float kg_per_m3);
float arrow_deep_in_straw_m(float energy_j);
float arrow_deep_in_soil_m(float energy_j);
/* `hash` itself while none was ever shot */
uint32_t arrows_hash(uint32_t hash, const Arrows *arrows);

static inline int32_t arrows_count(const Arrows *arrows) {
    return arrows->shot < ARROWS_MAX ? (int32_t)arrows->shot : ARROWS_MAX;
}
#endif
