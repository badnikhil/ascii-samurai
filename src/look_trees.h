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
#include "tree_form.h"
#include "tree_signs.h"

typedef struct { /* one cloud or one piece of wood, as the shaders read it; places from the origin
                  */
    Vec4 at;     /* the middle of a cloud; w: half its breadth. The thick end of wood; w: radius */
    Vec4 to;     /* cloud: x how deep and y how high for its breadth. The thin end; w: radius */
    Vec4 colour; /* of its brightest signs; w: how much light gets there, 0..1 */
    Vec4 own;    /* x: share of its signs to draw. y: a number of its own, 0..1. Cloud: z its kind, w
                  * how hard the wind blows there, 0..1. Wood: z which way it grows, TreeGrain,
                  * and w how far its letters are turned, rad */
} TreePart;

typedef enum { GRAIN_UP, GRAIN_RIGHT, GRAIN_LEFT, GRAIN_FLAT } TreeGrain;

typedef struct {
    TreePart *items; /* owned */
    int32_t count, capacity;
} TreeParts;

typedef struct {
    int32_t *first_cloud, *first_wood; /* owned: of each tree, and one more */
    TreeCloud *clouds;                 /* owned */
    TreeWood *wood;                    /* owned */
    const Tree *made_from;             /* and for which trees */
    int32_t made_count;
} TreeShapes;

#define TREE_SHADOW_MAPS 2
#define TREE_SIGN_RUNS (SIGN_PATTERNS * SIGN_RANGES)

typedef struct {
    TreeShapes shapes;
    TreeParts clouds, wood; /* in sight */
    /* what throws a shadow into each of the two maps, in sight or not: 0 the sharp one round her,
     * 1 the wide one */
    TreeParts cast_clouds[TREE_SHADOW_MAPS], cast_wood[TREE_SHADOW_MAPS];
    TreeParts signed_clouds;            /* those in sight again, by the pattern they wear */
    SignRun by_pattern[TREE_SIGN_RUNS]; /* pattern * SIGN_RANGES + range */
    TreeParts signed_wood[SIGN_RANGES];
} LookTrees;

MUST_CHECK bool look_trees_init(LookTrees *look);
void look_trees_shutdown(LookTrees *look); /* safe on a zeroed one */

typedef struct {
    const Trees *trees;
    const OrbitView *camera;
    Vec3 origin, about; /* what places are counted from; where the camera looks */
    Vec3 to_light;
    const WindField *wind;
    float aspect, alpha, time_s;
    float far_quality; /* 0..1, Quality.of[QUALITY_FAR] */
    int32_t day_of_year;
} TreesSeen;
void look_trees_collect(LookTrees *look, const TreesSeen *seen);

/* the brightest signs of a crown on a day of the year, and how much of its leaves it has, 0..1 */
typedef struct {
    Vec3 colour;
    float leaves;
} TreeDress;
TreeDress tree_dress(const Tree *tree, int32_t day_of_year);
#endif
