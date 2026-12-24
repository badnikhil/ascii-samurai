/* look_blow: her blow as the 3D picture shows it: the arc of letters that a fast blade leaves in
 * the air, and a bright line of letters on each thing where the blade met it.
 *
 * A Blow watches the simulation, one call after each of its steps, and never changes it. A letter
 * has its place in the air for good: the arc does not follow the blade, it goes out behind it. */
#ifndef LOOK_BLOW_H
#define LOOK_BLOW_H
#include <stdbool.h>
#include <stdint.h>

#include "colliders.h"
#include "hero_sword.h"

#define BLOW_MARKS                                                                \
    8 /* things met that are still bright; one more takes the place of the oldest \
       */
#define BLOW_LETTERS 2400

struct Sim;
struct LookScene;

typedef struct { /* where the blade met a thing: a piece of a loop round it, or of a line on a wall
                  */
    Vec3 middle, right, ahead; /* a place of the loop: middle + right cos + ahead sin */
    float from_rad, to_rad;    /* from where the blade came in; a line goes along `right` alone */
    bool is_line;
    float strength; /* 0..1, by the energy */
    int32_t age;    /* steps */
    ColliderId thing;
} BlowMark;

typedef struct {
    float tip_way_m[SWORD_TRAIL_STEPS]; /* how far the tip has come, for each slot of its trail */
    BlowMark marks[BLOW_MARKS];
    int32_t mark_count, next_mark;
} Blow;

/* after each step of the simulation; begins with a zeroed Blow */
void blow_step(Blow *blow, const struct Sim *sim);

typedef struct {        /* as blow.glsl reads it */
    Vec3 pos;           /* its middle, from the picture's origin */
    Vec3 along, over;   /* half its breadth and height */
    float light, white; /* 0..1: how much of it is left; 0 the colour of the arc, 1 white */
    float glyph;        /* code - 32 */
} BlowLetter;

typedef struct {
    BlowLetter letters[BLOW_LETTERS];
    int32_t letter_count;
} LookBlow;

/* what of it is in the picture that look_scene_collect has just collected */
void look_blow_collect(struct LookScene *look, const Blow *blow, const struct Sim *sim);
#endif
