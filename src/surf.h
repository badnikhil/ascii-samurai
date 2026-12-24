/* surf: the sea as it is heard from the land. The shore is looked for all around her. What is near
 * comes as single waves, each with its own height, place and moment; the rest of the shore runs
 * together into a murmur, lower the farther it is. How high the waves are: the wind. */
#ifndef SURF_H
#define SURF_H
#include "ears.h"
#include "sim.h"

#define SURF_WAYS 24 /* in which the shore is looked for */
#define SURF_BREAKERS 2

typedef struct {
    Vec3 at;
    float height; /* 1: the root mean square of all waves */
    float age_s;
    float lasts_s; /* the time between two waves when it broke */
} Breaker;

typedef struct {
    Rng rng;
    bool is_known;
    Vec2 seen_from;           /* where shore_m was last looked for all around */
    float shore_m[SURF_WAYS]; /* INFINITY: no shore that way */
    int32_t next_way;
    Breaker breakers[SURF_BREAKERS];
    int32_t next_breaker;
    float next_in_s;
} Surf;

void surf_init(Surf *surf, uint32_t seed);
/* after each step of the simulation; silent where the ground has no sea */
void surf_hear(Surf *surf, const Sim *sim, const Ears *ears, SoundStep *out);
#endif
