/* look_set: the things of a place that only the 3D picture knows: a house, a tree, lamps, a pond.
 * A scene builds its set once; the sim knows no more of it than the colliders that the scene adds.
 */
#ifndef LOOK_SET_H
#define LOOK_SET_H
#include <math.h>

#include "mat4.h"
#include "solid_mesh.h"

#define LOOK_LAMPS 12

/* what things are made of: the numbers after hero_mesh's, as in things.glsl */
typedef enum {
    THING_PROP = 15,
    THING_STONE,
    THING_TILE,
    THING_RIDGE,
    THING_PLANK,
    THING_POST,
    THING_PAPER, /* a sliding door of paper with light behind it */
    THING_LAMP,  /* a paper lantern */
    THING_FIRE,
    THING_FLAG,
    THING_BARK,
    THING_NEEDLE,
    THING_ROCK
} ThingStuff;

typedef struct LookSet {
    SolidMesh mesh; /* metres from `at` */
    Vec3 at;
    Vec4 lamps[LOOK_LAMPS]; /* also from `at`; w: how strong, 1 lights a yard */
    int32_t lamp_count;
    Vec4 pond; /* its middle from `at` and half its size; 0: none */
} LookSet;

#define LOOK_YAW_RAD \
    (PI_F / 3) /* letters that stand upright in the picture do so for this camera */
#define LOOK_DOWN_RAD 0.84f

/* the camera never turns, and leans little: the way to it, and to the right in its picture */
static inline Vec3 look_to_eye(void) {
    return (Vec3){ -cosf(LOOK_YAW_RAD) * cosf(LOOK_DOWN_RAD),
                   -sinf(LOOK_YAW_RAD) * cosf(LOOK_DOWN_RAD), sinf(LOOK_DOWN_RAD) };
}
static inline Vec3 look_picture_right(void) {
    return (Vec3){ sinf(LOOK_YAW_RAD), -cosf(LOOK_YAW_RAD), 0 };
}
#endif
