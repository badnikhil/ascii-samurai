/* fall_rock: the face of rock that the waterfall comes down: basalt, which cools into upright
 * columns of five to seven sides and breaks off column by column. Every column is one solid thing:
 * it is drawn as it stands, she walks round it or on it, and the water strikes it. */
#ifndef FALL_ROCK_H
#define FALL_ROCK_H
#include "colliders.h"
#include "waterfall.h"

#define FALL_COLUMNS_MAX 1200
#define FALL_CORNERS 6
#define FALL_COLUMN_M 0.66f /* from the middle of one to the next */

typedef struct {
    Vec2 at, corner[FALL_CORNERS]; /* metres in the world, counter-clockwise */
    float foot_m, top_m;           /* a foot over the pool hangs over the cave */
    uint32_t bits;                 /* its own random number */
    int32_t col, row;              /* its place in the net */
} FallColumn;

typedef struct { /* a piece that broke off and lies there */
    Vec3 from, to;    /* the ends of its middle line, metres in the world */
    float radius_m;
    uint32_t bits;
} FallenColumn;
#define FALLEN_COLUMNS 9

typedef struct {
    FallColumn columns[FALL_COLUMNS_MAX];
    int32_t count;
    FallenColumn fallen[FALLEN_COLUMNS];
    int32_t collider_count; /* the first ones of the sim are its own */
    uint32_t hash;
} FallRock;

/* the rock of a fall that is there, on the land that it was cut into; else none */
void fall_rock_make(FallRock *rock, const Waterfall *fall, const Terrain *t);
void fall_rock_add_colliders(FallRock *rock, Colliders *colliders);
/* the column that stands over or under a point; NULL: none */
const FallColumn *fall_rock_at(const FallRock *rock, Vec2 at_m);
#endif
