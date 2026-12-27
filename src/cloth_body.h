/* cloth_body: cloth against a body. Her body as solids, the rods, ovals and slices of hero_body.h
 * at one moment, and the way out of them for a piece of cloth: over the skin, and dragged along by
 * it. The solids of two moments tell how the skin moves between them. */
#ifndef CLOTH_BODY_H
#define CLOTH_BODY_H
#include <stdint.h>

#include "cloth.h"
#include "hero_body.h"
#include "vec.h"

#define SOLID_RODS_MAX 24
#define SOLID_OVALS_MAX 12
#define STUFF_BIT(stuff) (1u << (stuff))

typedef struct {
    Vec3 a, b;
    float radius_a_m, radius_b_m;
    uint32_t stuff; /* STUFF_BIT */
} SolidRod;

typedef struct {
    Vec3 centre, half; /* half its size forward, to the left and up */
    BodyAxes axes;
    uint32_t stuff;
} SolidOval;

typedef struct { /* the same part has the same index at every moment */
    int32_t rod_count, oval_count;
    SolidRod rods[SOLID_RODS_MAX];
    SolidOval ovals[SOLID_OVALS_MAX];
    BodyAxes stack_axes[BODY_STACK_COUNT]; /* the slices are those of BODY_STACKS */
    Vec3 stack_foot[BODY_STACK_COUNT];
} BodySolids;

typedef struct {     /* what a piece of cloth lies on */
    uint32_t stuffs; /* the kinds of parts it meets, a sum of STUFF_BIT */
    float margin_m;  /* how far off the skin it stays: its own thickness and what is under it */
} ClothUnder;

/* the parts of those kinds, their places counted from `origin` */
void body_solids_at(BodySolids *solids, const BodyPose *pose, Vec3 origin, uint32_t stuffs);
/* every free node of the piece that is inside goes to the nearest place outside, roughly */
void cloth_keep_out(Cloth *cloth, const ClothPiece *piece, ClothUnder under, const BodySolids *was,
                    const BodySolids *now);

/* `at`, or the nearest place beside her trunk if it lies in it. For cloth that is held at an arm:
 * the arm of a runner brushes through her hip. */
Vec3 body_beside_trunk(const BodyPose *pose, Vec3 at);

typedef struct { /* a place along a limb */
    Vec3 middle;
    Vec3 fwd, left;    /* unit, square to the limb and to each other */
    const Vec2 *sides; /* of the limb, a unit (fwd, left) for each column: where it belongs */
    float radius_m;
    Vec2 thinner;               /* on the side to which this points (fwd, left) by so much, m */
    Vec2 broader;               /* and to this side */
    int32_t first_col, end_col; /* only these columns go round it */
} LimbRound;

/* Keeps a row of a closed piece round the limb, each node on its own side of it. A leg is thinner
 * than the gap between two nodes and would step out between them; and unlike cloth_keep_out this
 * cannot leave a node on the wrong side. */
void cloth_keep_round(Cloth *cloth, const ClothPiece *piece, int32_t row, LimbRound limb);
#endif
