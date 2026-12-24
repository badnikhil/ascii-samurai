/* senses: what a creature notices of something: how strongly it sees, hears and smells it, each as
 * a rate per second at which it grows certain. Whoever has senses keeps the certainty itself,
 * lets it grow by these and fade by its own nature.
 *
 * Sight goes by movement: what stands still is hardly there. Sound carries with the wind, smell
 * only with it. All three fall with the square of the distance, as light and sound do and as a
 * plume of scent does that spreads to the sides and up. */
#ifndef SENSES_H
#define SENSES_H
#include "colliders.h"
#include "terrain.h"
#include "vec.h"

typedef struct { /* something that can be noticed */
    Vec3 at_m;   /* its middle */
    Vec2 vel_mps;
    float loud_m; /* over so far it is heard as clearly as SENSE_CLEAR, in still air */
    bool smells;
} Stimulus;

typedef struct { /* whoever notices, in this step */
    Vec3 eye_m;
    float facing_rad;
    float half_view_rad; /* to each side it sees nothing beyond this */
    float attention;     /* 0..1 of the eyes: little with the head in the grass */
    float light;         /* 0..1: how well it sees at this hour */
    const Terrain *terrain;
    const Colliders *colliders; /* what hides things from it; NULL: nothing does */
} Watcher;

#define SENSE_CLEAR 0.1f     /* 1/s: something is there */
#define SENSE_SIGHT_M 40.0f  /* so far off someone who walks across is seen that clearly */
#define SENSE_WALK_MPS 1.35f /* "walks" */
#define SENSE_SMELL_M 85.0f  /* so far down a light wind a person is smelt that clearly */

float sense_sight(const Watcher *who, const Stimulus *what);
/* wind_mps: at the height of its ears */
float sense_hearing(const Watcher *who, const Stimulus *what, Vec2 wind_mps);
float sense_smell(const Watcher *who, const Stimulus *what, Vec2 wind_mps);
/* how loud somebody on foot is, for Stimulus.loud_m */
float footsteps_loud_m(float speed_mps);
#endif
