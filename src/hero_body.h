/* hero_body: the shape of her body round the skeleton, in one table: which joints a part hangs on,
 * how thick it is and what it is made of. Whoever draws her reads it, and so does whatever has to
 * keep out of her: hair, sleeves, a sheath. Lengths are in skeleton.h.
 *
 * A part is a rod (a row of balls between two points, thick at each end as the table says) or an
 * oval. The trunk is two stacks of oval slices. Parts that she has twice are listed once, for the
 * left side: ask for each of body_sides(part.twice) sides. */
#ifndef HERO_BODY_H
#define HERO_BODY_H
#include <stdbool.h>
#include <stdint.h>

#include "skeleton.h"

typedef enum { /* what a part is */
               STUFF_SKIN,
               STUFF_SHIRT,
               STUFF_SLEEVE,
               STUFF_LEGGINGS,
               STUFF_SHOE,
               STUFF_HAIR,   /* on the head */
               STUFF_TAIL,   /* the ponytail: whoever lets it swing leaves these rods out */
               STUFF_SASH,   /* and the ribbon */
               STUFF_SHEATH, /* the sword's parts are not in the table: hero_sword.h has them */
               STUFF_HILT,
               STUFF_COLLAR,
               STUFF_HAKAMA, /* only as cloth */
               STUFF_GUARD,
               STUFF_BLADE,
               STUFF_COUNT
} BodyStuff;

typedef enum { TURNS_WITH_PELVIS, TURNS_WITH_CHEST, TURNS_WITH_HEAD, TURNS_NEVER } BodyTurn;

typedef struct { /* `share` of the way between two joints, and `at` (forward, left, up) from there
                  */
    Joint from, to;
    float share;
    BodyTurn turn;
    Vec3 at;
} BodyPoint;

typedef struct {
    BodyPoint a, b;
    float radius_a_m, radius_b_m;
    BodyStuff stuff;
    bool twice;
} BodyRod;

typedef struct {
    BodyPoint middle;
    Vec3 half; /* half its size forward, to the side and up, turning with middle.turn */
    BodyStuff stuff;
    bool twice;
} BodyOval;

typedef struct { /* one slice: how far up, half its size to the side and forward, its middle */
    float up_m, half_left_m, half_fwd_m, fwd_m;
} BodySlice;

typedef struct {
    Joint joint;
    BodyTurn turn;
    const BodySlice *slices; /* from below upwards */
    int32_t count;
    BodyStuff stuff;
} BodyStack;

#define BODY_SLICE_HALF_UP_M 0.045f /* half the height of the oval that stands for a slice */
#define BODY_STACK_COUNT 2

typedef struct { /* a skeleton at one moment */
    Vec3 joint[JOINT_COUNT];
    BodyAxes axes[TURNS_NEVER + 1]; /* by BodyTurn */
} BodyPose;

extern const BodyRod BODY_RODS[];
extern const int32_t BODY_ROD_COUNT;
extern const BodyOval BODY_OVALS[];
extern const int32_t BODY_OVAL_COUNT;
extern const BodyStack BODY_STACKS[BODY_STACK_COUNT];

/* between the last two steps; 1 is now */
BodyPose body_pose_at(const Skeleton *skeleton, float alpha);
/* of the left or the right one of a part that she has twice; SIDE_LEFT for the others */
Vec3 body_point(const BodyPose *pose, const BodyPoint *point, int32_t side);

static inline int32_t body_sides(bool twice) {
    return twice ? SIDE_COUNT : 1;
}
#endif
