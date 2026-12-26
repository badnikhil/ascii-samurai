/* blade_edge: how keen her katana is. Hard things take the edge off with the energy of the blow; a
 * wet stone gives it back (whetstone.h), one side of the blade at a time. A dull edge needs more
 * energy for the same cut: it sticks sooner. */
#ifndef BLADE_EDGE_H
#define BLADE_EDGE_H
#include <stdint.h>

#include "colliders.h"
#include "hero_sword.h"

#define EDGE_SIDES 2

typedef struct {
    float worn[EDGE_SIDES]; /* 0 keen, as a sword comes from the polisher .. 1 as blunt as a bar */
} BladeEdge;

/* in the step of a strike: what it met wears both sides */
void blade_edge_wear(BladeEdge *edge, const HeroSword *sword, const Colliders *colliders);
/* so much more energy a cut takes than with a keen edge: 0 none, 1 twice as much */
float blade_edge_blunt(const BladeEdge *edge);
/* 0 grey .. 1 a clear mirror: the one number that the picture reads */
float blade_edge_shine(const BladeEdge *edge);
uint32_t blade_edge_hash(const BladeEdge *edge);
#endif
