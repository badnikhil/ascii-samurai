/* hero_dress: her trunk as it is seen: the skin of neck and breast in the opening of her kimono,
 * the kimono with its two collars, the sash, the waistband of the hakama with the plate at its
 * back, and the knot. One body carries all of it: hero_dress_body is its surface, and every layer
 * lies on it by so many millimetres. Places are (forward, left, up) from the middle between the hip
 * joints of the standing figure. */
#ifndef HERO_DRESS_H
#define HERO_DRESS_H
#include "hero_form.h"

/* where the joints of the trunk are in the standing figure */
#define STAND_WAIST_M WAIST_TO_PELVIS_M
#define STAND_NECK_M (STAND_WAIST_M + WAIST_TO_NECK_M)
#define STAND_HEAD_M (STAND_NECK_M + NECK_TO_HEAD_M)
#define STAND_SHOULDER_M (SHOULDER_HEIGHT_M - HIP_HEIGHT_M)

static const Vec3 DRESS_KNOT_M = { -0.112f, 0, 0.176f }; /* of the sash, under the plate */

typedef struct {
    FormFrame pelvis, chest, head;
} TrunkFrames;

/* On the cloth over her body: turn_rad round her from the front to her left, `lift_m` off it. */
Vec3 hero_dress_body(float turn_rad, float up_m, float lift_m);

/* Robe and sleeves are one cloth and count their threads together. A place in it: metres to her
 * left from the middle of her front or back, metres down from the shoulder. */
#define DRESS_CLOTH_WIDE_M 1.28f
Vec2 hero_dress_cloth(float turn_rad, float up_m, bool in_front);
/* the same as MeshVertex.weave */
Vec3 hero_dress_weave(Vec2 cloth_m);

typedef struct { /* where the cloth goes over from the robe into a sleeve */
    Vec3 at;     /* of the standing figure */
    Vec3 in;     /* unit: on over the shoulder, along the cloth */
    Vec2 cloth_m;
} ArmholePoint;
ArmholePoint hero_dress_armhole(int32_t side, float turn_rad);

void hero_dress_cut(void);
void hero_dress_put(FormFitting *fit, const TrunkFrames *trunk);
#endif
