/* blow: her blow as it is remembered for the picture: the way of the tip, a mark on each thing
 * where the blade met it, and the breath that the world holds after a hard one.
 *
 * A Blow watches the simulation, one call after each of its steps, and never changes it. */
#ifndef BLOW_H
#define BLOW_H
#include <stdbool.h>
#include <stdint.h>

#include "colliders.h"
#include "hero_sword.h"

#define BLOW_MARKS 8 /* still bright; one more replaces the oldest */
/* the marks as they lie on a thing, m */
#define MARK_OFF_M 0.015f       /* so far off the thing */
#define MARK_PART_M 0.16f       /* a stroke where the blade touched: so far to each side */
#define MARK_PART_MOST_RAD 1.2f /* of a thin thing only the side that was hit */

struct Sim;

typedef struct { /* where the blade met a thing: a piece of a loop round it, or of a line on a wall
                  */
    Vec3 middle, right, ahead; /* a place of the loop: middle + right cos + ahead sin */
    float from_rad, to_rad;    /* from where the blade came in; a line goes along `right` alone */
    bool is_line;
    float strength; /* 0..1, by the energy */
    int32_t age;    /* steps */
    ColliderId thing;
    Vec3 normal;
    Vec3 hit, away; /* what flies off begins there and goes about that way */
    bool is_wood;
    bool is_board; /* of wood.h, which shows its cut itself: only splinters fly */
    bool flies; /* a loose stone: it is gone at once, and only sparks stay behind */
    uint32_t seed;
} BlowMark;

typedef struct {
    float tip_way_m[SWORD_TRAIL_STEPS]; /* how far the tip has come, for each slot of its trail */
    BlowMark marks[BLOW_MARKS];
    int32_t mark_count, next_mark;
    int32_t breath_steps; /* since a hard blow landed, counted from 1; 0: that is over */
    bool dims;            /* boards that are cut do not darken the world */
    bool severed;         /* something was cut in two by it: one is to see it part */
} Blow;

/* after each step of the simulation; begins with a zeroed Blow */
void blow_step(Blow *blow, const struct Sim *sim);

/* A hard blow on something solid holds the world's breath, at most once in 1.5 s: it goes dark
 * round her for a moment, and time runs slower. Both follow from the steps of the simulation. */
float blow_dim(const Blow *blow, float alpha); /* 0..1: how much of its light the world has lost */
float blow_pace(const Blow *blow);             /* simulated seconds for each real one */

/* the slot of the sword's trail that is `back` steps old */
static inline int32_t blow_trail_slot(const HeroSword *sword, int32_t back) {
    return (sword->trail_head - back + SWORD_TRAIL_STEPS) % SWORD_TRAIL_STEPS;
}
#endif
