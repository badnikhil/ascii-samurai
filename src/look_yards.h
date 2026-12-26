/* look_yards: the ground of the village as the 3D picture reads it, by what stands there and where
 * its people walk: how much a place is walked on, how damp it is, whether it is swept or straw lies
 * there, where grass creeps in, and how far off the way of the cart is. Worked out once for a
 * village. Picture only. */
#ifndef LOOK_YARDS_H
#define LOOK_YARDS_H
#include "village_ways.h"

#define LOOK_YARDS_CELL_M 0.25f
#define LOOK_YARDS_CELLS 400 /* along a side: 100 m, all that a village reaches */
#define LOOK_YARDS_CART_M 2.0f /* farther from its way than this is all the same */

typedef struct {     /* 0..255 each */
    uint8_t walked;  /* over 128: so much; under it: so much grass creeps in */
    uint8_t damp;
    uint8_t swept;   /* over 128: so clean; under it: so much straw */
    uint8_t cart;    /* how far off its way is, 255: LOOK_YARDS_CART_M or more */
} LookYard;

typedef struct {
    LookYard *cells; /* owned; NULL: no village */
    Vec2 low_m;      /* its south-west corner in the world */
    uint32_t made;   /* how many villages so far: a new number when the card has to load it again */
    uint32_t of;     /* the village it was made from */
} LookYards;

/* does nothing when it knows this village; without memory (with a message) it has no yards */
void look_yards_collect(LookYards *yards, const Village *village, const VillageWays *ways);
void look_yards_free(LookYards *yards); /* safe on a zeroed one */
/* the cell under a place; plain ground outside */
LookYard look_yard_at(const LookYards *yards, Vec2 at_m);
#endif
