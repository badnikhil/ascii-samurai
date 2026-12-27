/* bamboo_fall: what a blade does to the culms, and how what it cut off comes down.
 *
 * A culm that is cut through leaves its stump, and its upper part stands on the slanted face of the
 * cut. From there on only weights move it: it slides down the face, is held upright by it no better
 * than the breadth of the face allows, tips, and bends like the culm it was. The ground, stumps,
 * living culms (which are pushed aside), other parts, trees and she herself are in its way. At rest
 * it sleeps. */
#ifndef BAMBOO_FALL_H
#define BAMBOO_FALL_H
#include "bamboo.h"
#include "blade_strike.h"
#include "clippings.h"

typedef struct {
    const WindField *wind;
    const Terrain *terrain;
    Clippings *leaves; /* those that are shaken off */
    const Vec3 *her;   /* where she stands, or NULL */
    float calendar_day;
} BambooAround;

/* In the step of the strike. What was cut keeps its old shape in `colliders` until something is
 * added there. */
void bamboo_feel_blade(Bamboo *bamboo, Colliders *colliders, const BladeStrike *strike,
                       Vec3 blade_mps, const BambooAround *around);
void bamboo_fall_step(Bamboo *bamboo, Colliders *colliders, const BambooAround *around, float dt_s);
/* one that lies moves again; one that still waits on its stump goes on waiting */
void bamboo_part_wake(BambooPart *part, Colliders *colliders);
uint32_t bamboo_parts_hash(const Bamboo *bamboo, uint32_t hash);
/* `count` leaves out of the crown between two places */
void bamboo_shed(const BambooAround *around, const Vec3 crown[2], int32_t count, uint32_t seed);
#endif
