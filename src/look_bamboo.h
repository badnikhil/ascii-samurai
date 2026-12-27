/* look_bamboo: which culms the card needs for one picture: those in sight, and those whose shadow
 * falls into it. Knows no GL. */
#ifndef LOOK_BAMBOO_H
#define LOOK_BAMBOO_H
#include "bamboo.h"
#include "must_check.h"
#include "orbit.h"
#include "vec.h"

typedef struct { /* one culm as bamboo.glsl takes it; places from LookScene.origin */
    Vec3 foot;
    float height_m;
    Vec2 lean, rate;
    float radius_m, leaf_from;
    uint32_t seed;
    float has_leaves; /* 0: a young shoot; else 1, and more by how much snow is in its crown, 0..1 */
} LookCulm;

/* A stump, or a part that was cut off: the culm as it stood, which of it this is, and where eight
 * places of that are now. */
typedef struct {
    Vec3 foot;
    float height_m;
    Vec2 lean;      /* as it stood */
    float from, to; /* shares of the height */
    float radius_m, leaf_from;
    uint32_t seed;
    float has_leaves;
    Vec4 node[BAMBOO_PART_NODES]; /* w: of the first three the way square to the lower cut, of the
                                     next three to the upper, both as it stood */
    Vec3 low_mps, high_mps;       /* of its two ends */
} LookCutCulm;

typedef enum { /* for whom the culms are drawn */
               BAMBOO_IN_SIGHT,
               BAMBOO_SHADES_NEAR, /* into the sharp shadow map round her */
               BAMBOO_SHADES_FAR,
               BAMBOO_GROUPS
} BambooGroup;

typedef struct {
    int32_t first, count; /* of LookBamboo.culms */
} LookCulms;

typedef struct {
    LookCulm *culms; /* owned; the groups one after the other */
    LookCulms group[BAMBOO_GROUPS];
    LookCutCulm *pieces; /* owned; the stumps, then the parts */
    int32_t stump_count, piece_count;
    const uint8_t *fallen; /* the dead leaves, Bamboo.fallen; NULL where no bamboo grows */
    int32_t fallen_cols, fallen_rows;
    uint32_t planted_hash; /* changes with them */
} LookBamboo;

typedef struct {
    OrbitView camera;
    float across, over; /* tangents of half the angles of view */
    Vec3 origin, her;
    Vec3 to_light;
    float shadow_near_m; /* half the breadth of the sharp shadow map */
    const float *snow;   /* BambooSnow.load */
    float back_s;        /* the picture is so much older than the simulation */
} BambooSight;

MUST_CHECK bool look_bamboo_init(LookBamboo *look);
void look_bamboo_shutdown(LookBamboo *look); /* safe on a zeroed one */
void look_bamboo_collect(LookBamboo *look, const Bamboo *bamboo, const BambooSight *sight);
#endif
