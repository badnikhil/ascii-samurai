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

#define BLOW_MARKS 8 /* still bright; one more replaces the oldest */
#define BLOW_LETTERS 2400
#define BLOW_NEAR 4096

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
    Vec3 normal;
    Vec3 hit, away; /* what flies off begins there and goes about that way */
    bool is_wood;
    bool flies; /* a loose stone: it is gone at once, and only sparks stay behind */
    uint32_t seed;
} BlowMark;

typedef struct {
    float tip_way_m[SWORD_TRAIL_STEPS]; /* how far the tip has come, for each slot of its trail */
    BlowMark marks[BLOW_MARKS];
    int32_t mark_count, next_mark;
    int32_t breath_steps; /* since a hard blow landed, counted from 1; 0: that is over */
} Blow;

/* after each step of the simulation; begins with a zeroed Blow */
void blow_step(Blow *blow, const struct Sim *sim);

/* A hard blow on something solid holds the world's breath, at most once in 1.5 s: it goes dark
 * round her for a moment, and time runs slower. Both follow from the steps of the simulation. */
float blow_dim(const Blow *blow, float alpha); /* 0..1: how much of its light the world has lost */
float blow_pace(const Blow *blow);             /* simulated seconds for each real one */

#define BLOW_TRACE 17
typedef struct { /* a mark as it lies on what is seen: a solid thing is simpler than its picture */
    uint32_t seed; /* the mark's; it is worked out once */
    int32_t count; /* 0: along the solid thing itself, or: */
    bool is_bare;  /* no face near: no mark */
    Vec3 at[BLOW_TRACE];
} BlowTrace;

typedef struct {        /* as blow.glsl reads it */
    Vec3 pos;           /* its middle, from the picture's origin */
    Vec3 along, over;   /* half its breadth and height */
    float light, white; /* 0..1: how much of it is left; 0 the colour of the arc, 1 white, or: */
    float glyph;        /* code - 32, or BLOW_HALO */
} BlowLetter;
#define BLOW_SPARK 2.0f    /* in place of `white` */
#define BLOW_SPLINTER 3.0f /* the same */
#define BLOW_DUST 4.0f     /* the same */
#define BLOW_HALO -1.0f    /* no sign: a soft light */

typedef struct {
    BlowLetter letters[BLOW_LETTERS];
    int32_t letter_count;
    BlowTrace traces[BLOW_MARKS];
    int32_t near[BLOW_NEAR], near_count; /* the first corner of each face round the last mark */
    float dim;                           /* blow_dim, or 0 when that is switched off */
} LookBlow;

/* what of it is in the picture that look_scene_collect has just collected */
void look_blow_collect(struct LookScene *look, const Blow *blow, const struct Sim *sim, bool dims);
#endif
