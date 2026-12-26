/* How a culm of a size bends: its stiffness against its weight and that of its leaves. */
#include <math.h>

#include "bamboo.h"
#include "physics_constants.h"

/* Young's modulus along the grain: strips of moso have 5 GPa at the inner and 11.5 at the outer
 * face, where a tube has most of its stiffness (doi 10.3390/f12121654), whole pieces 13 to 17
 * (BioResources 17(1) 400).
 * Weight of the living, wet culm, worked out: dry it has 760 kg/m^3, and fresh 45 to 90 % of that
 * in water (doi 10.3390/buildings15203740), which swells it by some 10 to 20 % (estimated). */
#define YOUNG_PA 12e9f
#define LIVING_KG_PER_M3 1100.0f
#define INNER_PART 0.8f       /* the hollow against the whole thickness: walls of a tenth */
#define LEAVES_PER_CULM 0.30f /* kg of twigs and leaves for each kg of culm; estimated */
#define BEAM_SLICES 32

/* The leaves in the wind: drag area by the metre of leafy culm, estimated from a crown some 0.9 m
 * wide that lets half of the air through. */
#define DRAG_M2_PER_M 0.36f

#define SHAPES 2
/* It may bend in two ways: the slope grows with these powers of the share of the height. The first
 * is the one the culms are drawn with; a heavy one bends more in its thin upper part. */
static const float POWER[SHAPES] = { 2, 7 };

typedef struct { /* of each pair of shapes, for one radian at the top */
    float inertia[SHAPES][SHAPES];
    float stiffness[SHAPES][SHAPES]; /* less what gravity takes away */
} Bending;

typedef struct {
    float s, metre_m; /* its share of the height, and how long it is */
    float kg, bends;  /* with its leaves; N m^2 */
} Slice;

static Slice slice_at(const BambooCulm *culm, float s);
static void add_slice(Bending *sum, const Slice *slice, float height_m);
static float slowest_per_s2(const Bending *of);

BambooBeam bamboo_beam(float height_m, float radius_m, float leaf_from) {
    const BambooCulm culm = { .height_m = height_m, .radius_m = radius_m, .leaf_from = leaf_from };
    Bending sum = { 0 };
    for (int32_t i = 0; i < BEAM_SLICES; i++) {
        const Slice slice = slice_at(&culm, ((float)i + 0.5f) / BEAM_SLICES);
        add_slice(&sum, &slice, height_m);
    }
    const float inertia = sum.inertia[0][0];
    const float middle = (1 + leaf_from) / 2; /* where the wind has its hold */
    const float drag_n = 0.5f * AIR_DENSITY_KGM3 * DRAG_M2_PER_M * height_m * (1 - leaf_from);
    const float arm_m = bamboo_aside_m(height_m, middle * height_m);
    return (BambooBeam){ inertia, slowest_per_s2(&sum), drag_n * arm_m / inertia };
}

Vec3 bamboo_axis(const BambooCulm *culm, Vec2 lean, float s) {
    const float l2 = vec2_dot(lean, lean), s2 = s * s, s4 = s2 * s2;
    const float aside = s2 * s * (1.0f / 3 - l2 * s4 * (1.0f / 42 - l2 * s4 / 1320));
    const float up = s * (1 - l2 * s4 * (0.1f - l2 * s4 / 216));
    return vec3_scale((Vec3){ aside * lean.x, aside * lean.y, up }, culm->height_m);
}

float bamboo_stiffness_nm2(const BambooCulm *culm, float s) {
    return slice_at(culm, s).bends;
}

float bamboo_kg_per_m(const BambooCulm *culm, float s) {
    const Slice slice = slice_at(culm, s);
    return slice.kg / slice.metre_m;
}

static Slice slice_at(const BambooCulm *culm, float s) {
    const float wall = 1 - INNER_PART * INNER_PART;
    const float bends = 1 - INNER_PART * INNER_PART * INNER_PART * INNER_PART;
    const float r = bamboo_radius_m(culm, s * culm->height_m), r2 = r * r;
    const float foot = culm->radius_m, tip = BAMBOO_TIP_RADIUS_M;
    const float mean_r2 = (foot * foot + foot * tip + tip * tip) / 3;
    const float leaves =
        s > culm->leaf_from ? LEAVES_PER_CULM * mean_r2 / (1 - culm->leaf_from) : 0;
    const float metre_m = culm->height_m / BEAM_SLICES;
    return (Slice){ s, metre_m, LIVING_KG_PER_M3 * PI_F * wall * (r2 + leaves) * metre_m,
                    YOUNG_PA * PI_F / 4 * bends * r2 * r2 };
}

/* with the slopes s^a and s^b: how far aside, how far down and how curved it is there */
static void add_slice(Bending *sum, const Slice *slice, float height_m) {
    for (int32_t i = 0; i < SHAPES * SHAPES; i++) {
        const float a = POWER[i / SHAPES], b = POWER[i % SHAPES];
        const float both = powf(slice->s, a + b);
        const float aside2 = height_m * height_m * both * slice->s * slice->s / ((a + 1) * (b + 1));
        const float drops = height_m * both * slice->s / (a + b + 1);
        const float curve2 = a * b * both / (slice->s * slice->s * height_m * height_m);
        sum->inertia[i / SHAPES][i % SHAPES] += slice->kg * aside2;
        sum->stiffness[i / SHAPES][i % SHAPES] +=
            slice->bends * curve2 * slice->metre_m - slice->kg * GRAVITY_MPS2 * drops;
    }
}

/* The square of the lowest angular frequency of the two shapes together (method of Ritz): the
 * lower root of det(stiffness - x inertia) = 0. Within 11 % of the finite elements, and above. */
static float slowest_per_s2(const Bending *of) {
    const float (*k)[SHAPES] = of->stiffness, (*m)[SHAPES] = of->inertia;
    const float squares = m[0][0] * m[1][1] - m[0][1] * m[0][1];
    const float half = (k[0][0] * m[1][1] + k[1][1] * m[0][0]) / 2 - k[0][1] * m[0][1];
    const float rest = k[0][0] * k[1][1] - k[0][1] * k[0][1];
    return (half - sqrtf(half * half - squares * rest)) / squares;
}
