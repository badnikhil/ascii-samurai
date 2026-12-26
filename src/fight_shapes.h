/* fight_shapes: what is solid in a fight. A blade is three straight pieces along its curve, 30 mm
 * high and 7 mm thick; a body is a dozen rounded pieces along its bones, a hat a cone. Between any
 * two of them: how far apart, where, and which way. */
#ifndef FIGHT_SHAPES_H
#define FIGHT_SHAPES_H
#include <stdint.h>

#include "skeleton.h"
#include "thrown_katana.h"

#define BLADE_PIECES 3
#define BLADE_HALF_HIGH_M 0.015f
#define BLADE_HALF_THICK_M 0.0035f

typedef struct {
    Vec3 at[BLADE_PIECES + 1]; /* from the guard to the tip */
    Vec3 edge, flat;           /* unit: out of the edge, out of its left side */
    float long_m, bends_m;     /* how far the curve is off the straight line of its ends */
} BladeShape;

typedef enum {
    SOLID_HEAD,
    SOLID_BELLY,
    SOLID_BREAST,
    SOLID_SHOULDERS,
    SOLID_LAP, /* the cloth over the thighs, where no blade goes between them */
    SOLID_ARM, /* pairs, the left one first */
    SOLID_FOREARM = SOLID_ARM + SIDE_COUNT,
    SOLID_THIGH = SOLID_FOREARM + SIDE_COUNT,
    SOLID_SHANK = SOLID_THIGH + SIDE_COUNT,
    SOLID_COUNT = SOLID_SHANK + SIDE_COUNT
} BodySolid;

typedef struct {
    Vec3 a, b;
    Vec3 a_mps, b_mps;
    float radius_m;
} Rounded;

typedef struct {
    Rounded part[SOLID_COUNT];
    Vec3 hat_apex, hat_axis, hat_mps; /* the axis goes up */
    float hat_radius_m, hat_deep_m;   /* 0: none */
    Vec3 middle;                      /* all of it lies within reach_m from here */
    float reach_m, fastest_mps;       /* of any place of it */
} BodyShape;

typedef struct {
    float gap_m;       /* between the surfaces; below 0 so deep in each other */
    float apart_m;     /* between the middle lines */
    Vec3 at;           /* on the surface, between the two */
    Vec3 normal;       /* unit, from the other to the blade asked about */
    Vec3 other_mps;    /* of the body there */
    float along, over; /* on this blade and on the other one, metres from the guard */
    bool is_inside;    /* of both pieces, not at an end of one */
} BladeGap;

/* the joints each part goes from and to */
extern const uint8_t SOLID_ENDS[SOLID_COUNT][2];
BladeShape blade_shape(const KatanaPose *pose, float long_m);
/* `was` may be NULL: at rest. Joints of `was` are where they were dt_s ago. */
BodyShape body_shape(const Skeleton *body, const Vec3 was[JOINT_COUNT], const BodyBuild *build,
                     float hat_radius_m, float hat_apex_m, float dt_s);
BladeGap blade_to_blade(const BladeShape *blade, int32_t piece, const BladeShape *other,
                        int32_t other_piece);
BladeGap blade_to_part(const BladeShape *blade, int32_t piece, const Rounded *part);
BladeGap blade_to_hat(const BladeShape *blade, const BodyShape *body);
/* Cheap, and never wrong when it says yes: between each piece of the blade and that rounded line
 * is more than `gap_m`. */
bool blade_misses(const BladeShape *blade, Vec3 a, Vec3 b, float radius_m, float gap_m);
bool blade_misses_blade(const BladeShape *blade, const BladeShape *other, float gap_m);
bool blade_misses_body(const BladeShape *blade, const BodyShape *body, float gap_m);
bool blade_misses_hat(const BladeShape *blade, const BodyShape *body, float gap_m);
/* the nearest points of two straight lines a to b and c to d, as shares of each */
void nearest_shares(Vec3 a, Vec3 b, Vec3 c, Vec3 d, float *s, float *t);
#endif
