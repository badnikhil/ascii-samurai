/* look_trees: the trees of one display frame for the 3D picture: which clouds and which pieces of
 * wood are in sight, bent as the wind bends them, and which throw a shadow into it. Their shapes
 * are worked out once, when the trees are planted. */
#ifndef LOOK_TREES_H
#define LOOK_TREES_H
#include <stdbool.h>
#include <stdint.h>

#include "mat4.h"
#include "must_check.h"
#include "orbit.h"
#include "snow_trees.h"
#include "tree_dress.h"
#include "tree_shapes.h"
#include "tree_signs.h"

typedef struct { /* one cloud or one piece of wood, as the shaders read it; places from the origin
                  */
    Vec4 at;     /* the middle of a cloud; w: half its breadth. The thick end of wood; w: radius */
    Vec4 to;     /* cloud: x how deep and y how high for its breadth, z how far to the right of
                  * its trunk, w how much it faces the light, 0..1. The thin end; w: radius */
    Vec4 colour; /* of its brightest signs; w: how much light gets there, 0..1 */
    /* For the body of wood own.xzw is how aslant its thick end is cut: Felled, felled_clip. */
    Vec4 own;    /* x: share of its signs to draw. y: a number of its own, 0..1. Cloud: z its Foliage
                  * and as a fraction how much snow lies on it, w how hard the wind blows there,
                  * 0..1. Wood: z which way it grows, TreeGrain,
                  * and w how far its letters are turned, rad */
} TreePart;

typedef enum { GRAIN_UP, GRAIN_RIGHT, GRAIN_LEFT, GRAIN_FLAT } TreeGrain;

typedef struct {
    TreePart *items; /* owned */
    int32_t count, capacity;
} TreeParts;

/* petals are thin: a sun or moon lower than this, the sine of its height, comes through all of them */
#define TREE_BLOOM_CASTS_FROM 0.22f
#define TREE_SHADOW_MAPS 2
#define TREE_SIGN_RUNS (SIGN_PATTERNS * SIGN_RANGES)

typedef struct {
    TreeShapes shapes;
    TreeParts clouds, wood; /* in sight */
    TreeParts far_clouds;   /* those so far off that a coarse ball will do, not in `clouds` */
    /* what throws a shadow into each of the two maps, in sight or not: 0 the sharp one round her,
     * 1 the wide one */
    TreeParts cast_clouds[TREE_SHADOW_MAPS], cast_wood[TREE_SHADOW_MAPS];
    TreeParts mirrored_clouds, mirrored_wood; /* that a canal shows */
    TreeParts signed_clouds;            /* those in sight again, by the pattern they wear */
    SignRun by_pattern[TREE_SIGN_RUNS]; /* pattern * SIGN_RANGES + range */
    TreeParts signed_wood[SIGN_RANGES];
} LookTrees;

MUST_CHECK bool look_trees_init(LookTrees *look);
void look_trees_shutdown(LookTrees *look); /* safe on a zeroed one */

typedef struct { /* water in which the trees stand mirrored */
    bool is_there;
    Vec2 middle_m, half_m;
    float water_m; /* how high it lies */
} Canal;

typedef struct {
    const Trees *trees;
    const struct Wood *wood; /* the pieces of those that were felled, */
    const Terrain *terrain; /* and the ground they lie on */
    const OrbitView *camera;
    Vec3 origin, about; /* what places are counted from; where the camera looks */
    Vec3 to_light;
    const WindField *wind;
    float aspect, alpha, time_s;
    float far_quality; /* 0..1, Quality.of[QUALITY_FAR] */
    Canal canal;
    int32_t day_of_year;
    const SnowTrees *on_trees;
    const Snow *snow; /* NULL: none lies */
} TreesSeen;
void look_trees_collect(LookTrees *look, const TreesSeen *seen);

#endif
