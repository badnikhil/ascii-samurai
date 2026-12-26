/* blade_strike: the blade meets solid things. Along the way it takes through a step the first thing
 * it touches decides: wood lets the edge in until its energy is used up, stone and everything the
 * flat hits throws it back, and a loose stone is knocked away and slows it down.
 *
 * The blade counts as a line without thickness. In a blow it swings about the same point before
 * and after, so what a thing feels at the place where it is hit is a mass of 2 E / v^2. No friction
 * between blade and thing, so nothing is set spinning. */
#ifndef BLADE_STRIKE_H
#define BLADE_STRIKE_H
#include <stdbool.h>
#include <stdint.h>

#include "bodies.h"
#include "colliders.h"
#include "cut.h"

typedef enum {
    STRIKE_NONE,
    STRIKE_THROUGH, /* into or through what it can cut, and still going */
    STRIKE_KNOCKED, /* a body flies off and the blow goes on, slower */
    STRIKE_THROWN,  /* thrown back or stopped by something hard */
    STRIKE_STUCK    /* in something it could not cut through */
} StrikeKind;

#define BLADE_THROUGH_MAX 8 /* things that the edge is in during one step */

typedef struct { /* a thing that the edge goes through */
    ColliderId collider;
    Vec3 at, normal; /* a place of the cut and the way square to it, upwards */
    float share;     /* of the step: when */
    float energy_j;  /* what it took in this step */
    bool is_out;     /* on the other side; false: it is still in it, or stuck */
    bool is_severed; /* false: the point only drew a cut in its side */
} BladeThrough;

typedef struct {
    StrikeKind kind;
    float share;            /* of its way: how far the blade came in this step */
    float speed_left;       /* THROUGH, KNOCKED: of what it had, 0..1 */
    Vec3 vel_base, vel_tip; /* THROWN: m/s, afterwards */
    float energy_j;         /* what the blade lost */
    Vec3 at, normal;        /* where it touched, and the way out of the thing there */
    ColliderId collider;    /* or COLLIDER_NONE */
    BodyId body;            /* or BODY_NONE */
    ColliderId inside;      /* THROUGH: what it is still in at the end of the step, or none */
    BladeThrough through[BLADE_THROUGH_MAX];
    int32_t through_count;
} BladeStrike;

/* `inside` is that of the step before. Bodies that somebody carries (her own, animals) are left
 * alone; `bodies` or `colliders` may be NULL. A body that is hit is put back to where it was then
 * and gets its impulse. A thing the blade is in from the start and did not cut into lets it
 * out. With `inside` every thing it can cut and is in has been cut into: several may stand along
 * the blade. */
BladeStrike blade_strike(const BladeWay *way, ColliderId inside, const Colliders *colliders,
                         Bodies *bodies);
/* from the blade to the nearest solid thing, below 0 when it is in one. Only what stands no further
 * from the middle of the blade than its ends do counts: FLT_MAX when there is nothing. */
float blade_gap_m(const BladeLine *blade, const Colliders *colliders);
#endif
