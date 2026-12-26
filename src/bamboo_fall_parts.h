/* shared inside bamboo_fall alone: a part on its way through a step, and what is near it */
#ifndef BAMBOO_FALL_PARTS_H
#define BAMBOO_FALL_PARTS_H
#include "bamboo_fall.h"

#define FALL_PIECES (BAMBOO_PART_NODES - 1)
#define FALL_NEAR 48        /* upright things near one part; those beyond are not met */
#define FALL_GRIP 0.3f      /* friction of culm on culm, smooth and wet; estimated */
#define FALL_PARTS_MPS 1.5f /* two that are in each other already go apart so fast */

typedef struct {  /* from the foot of the part's own culm: a living culm, a stump, a trunk, a wall's
                     worth of posts, she */
    int32_t culm; /* or -1 */
    Vec2 foot;
    float z0, z1;
    float radius_m, thinner; /* at z0, and by so much less for each metre up */
} FallUpright;

typedef struct {
    BambooPart *part;
    Vec3 before[BAMBOO_PART_NODES]; /* the short step */
    float radius_m[BAMBOO_PART_NODES];
    Vec3 foot;     /* of the culm it was: places of the part are from there */
    Vec3 min, max; /* where in the world it can come to in this step */
    FallUpright near[FALL_NEAR];
    int32_t near_count;
    float hits_ground_mps; /* the hardest in this step */
    Vec3 ground_at;
} Falling;

void fall_find_near(Falling *of, const Bamboo *bamboo, const Colliders *colliders, const Vec3 *her);
void fall_meet_uprights(Falling *of, Bamboo *bamboo, float dt_s);
/* a.part is awake; b may sleep and then does not move */
void fall_meet_each_other(Falling *a, Falling *b, Bamboo *bamboo, float dt_s);
#endif
