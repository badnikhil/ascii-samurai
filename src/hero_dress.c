#include "hero_dress.h"

#include "hero_body.h"
#include "hero_mesh.h"
#include "hero_shape.h"

#define NECK_COLS 32
#define NECK_ROWS 24
#define ROBE_COLS 56
#define ROBE_ROWS 30
#define COLLAR_COLS 6
#define COLLAR_ROWS 60
#define BELT_COLS 40
#define BELT_ROWS 9
#define PLATE_COLS 12
#define PLATE_ROWS 6
#define KNOT_COLS 10
#define KNOT_ROWS 8

/* clang-format off */
/* The robe over her body, chosen by eye and measured afterwards: 0.82 m round the breast, 0.60
 * round the waist; the hips (HIPS in hero_drape.c) have 0.90. The small of the back lies further
 * forward than the shoulder blades and the seat.
 * up, half breadth, front, back */
static const float BODY[][4] = {
    { 0.535f, 0.0480f, 0.0340f, 0.0580f }, { 0.515f, 0.0560f, 0.0430f, 0.0650f },
    { 0.500f, 0.0680f, 0.0500f, 0.0710f }, { 0.485f, 0.1010f, 0.0570f, 0.0775f },
    { 0.468f, 0.1360f, 0.0640f, 0.0830f }, { 0.448f, 0.1560f, 0.0710f, 0.0880f },
    { 0.415f, 0.1600f, 0.0800f, 0.0925f }, { 0.380f, 0.1580f, 0.0870f, 0.0940f },
    { 0.345f, 0.1480f, 0.0900f, 0.0920f }, { 0.300f, 0.1320f, 0.0890f, 0.0860f },
    { 0.250f, 0.1200f, 0.0840f, 0.0770f }, { 0.200f, 0.1130f, 0.0800f, 0.0710f },
    { 0.165f, 0.1130f, 0.0800f, 0.0720f }, { 0.110f, 0.1290f, 0.0850f, 0.0870f },
    { 0.060f, 0.1500f, 0.0920f, 0.1030f },
};
/* the skin under it, up into the jaw; the last: how far the middle lies ahead */
static const float NECK[][5] = {
    { 0.606f, 0.0440f, 0.0450f, 0.0480f,  0.0060f },
    { 0.585f, 0.0450f, 0.0440f, 0.0490f,  0.0030f },
    { 0.560f, 0.0440f, 0.0430f, 0.0500f,  0.0000f },
    { 0.535f, 0.0440f, 0.0420f, 0.0520f, -0.0010f },
    { 0.515f, 0.0475f, 0.0420f, 0.0560f, -0.0010f },
    { 0.500f, 0.0560f, 0.0435f, 0.0600f,  0.0000f },
    { 0.485f, 0.0760f, 0.0470f, 0.0650f,  0.0000f },
    { 0.468f, 0.1050f, 0.0530f, 0.0700f,  0.0000f },
    { 0.448f, 0.1250f, 0.0610f, 0.0740f,  0.0000f },
    { 0.415f, 0.1330f, 0.0710f, 0.0780f,  0.0000f },
    { 0.380f, 0.1330f, 0.0790f, 0.0800f,  0.0000f },
    { 0.330f, 0.1200f, 0.0810f, 0.0780f,  0.0000f },
};
/* The edge of the left half, which lies over the right one: up, how far to her left. The other half
 * is its mirror image. */
static const float COLLAR_EDGE[][2] = {
    { 0.500f, 0.0660f }, { 0.488f, 0.0610f }, { 0.465f, 0.0520f }, { 0.430f, 0.0350f },
    { 0.390f, 0.0130f }, { 0.350f, -0.0100f }, { 0.300f, -0.0360f }, { 0.250f, -0.0560f },
    { 0.190f, -0.0700f }, { 0.060f, -0.0800f },
};
/* clang-format on */

#define COLLAR_NAPE_UP_M 0.528f /* the collar behind her neck */
#define COLLAR_FOOT_UP_M 0.225f /* its ends, in the sash */
#define BUST_UP_M 0.335f
#define BUST_ASIDE_M 0.064f
#define BUST_OUT_M 0.036f
#define BUST_BETWEEN 0.72f   /* cloth spans from one to the other: so much of it in the middle */
#define OVER_LEFT_M 0.0045f  /* the left half lies on the right one */
#define CROSSING_UP_M 0.367f /* where the edges cross: as COLLAR_EDGE says */
#define UNDER_LEFT_M (-0.0060f)
#define COLLAR_NAPE_WIDE 0.62f /* of its breadth in front */
#define TUCK_M 0.0045f         /* the folds where the robe goes into the sash */
#define TUCKS 13

/* the collar across, from the opening outwards: how far, and how high over the cloth */
static const Vec2 COLLAR_OUTER[COLLAR_COLS] = { { 0.0005f, -0.0060f }, { 0, 0.0050f },
                                                { 0.008f, 0.0084f },   { 0.024f, 0.0088f },
                                                { 0.0400f, 0.0072f },  { 0.0420f, -0.0020f } };
/* the one of the robe under it looks out by a finger's breadth */
static const Vec2 COLLAR_INNER[COLLAR_COLS] = { { -0.0095f, -0.0110f }, { -0.0100f, -0.0030f },
                                                { -0.0070f, 0.0002f },  { -0.0010f, 0.0008f },
                                                { 0.0060f, 0.0004f },   { 0.0120f, -0.0020f } };

typedef struct { /* a band round her: from up_m[0] down to up_m[1] */
    float up_m[2], lift_m, bulge_m;
    int32_t turns; /* of the cloth, one over the other */
    uint8_t stuff;
} Belt;
static const Belt SASH = { { 0.248f, 0.150f }, 0.006f, 0.0045f, 3, STUFF_SASH };
static const Belt WAISTBAND = { { 0.176f, 0.140f }, 0.012f, 0.0035f, 1, STUFF_LEGGINGS };

static Vec3 body_surface(float turn_rad, float up_m);
static void cut_neck(void);
static float neck_relief(float left_m, float up_m);
static void cut_robe(void);
static float edge_turn(float up_m);
static float robe_lift(float turn_rad, float up_m);
static float turn_on_body(Vec3 at);
static void cut_collar(const Vec2 across[COLLAR_COLS], int32_t layer);
static Vec3 collar_way(float t);
static float collar_layer(float t);
static void cut_belt(const Belt *belt);
static void cut_plate(void);
static void cut_knot(void);
static void share_with_chest(const Vec3 *points, int32_t count);

Vec3 hero_dress_body(float turn_rad, float up_m, float lift_m) {
    const float step = 0.004f; /* metres, and radians */
    const Vec3 across =
        vec3_sub(body_surface(turn_rad + step, up_m), body_surface(turn_rad - step, up_m));
    const Vec3 up =
        vec3_sub(body_surface(turn_rad, up_m + step), body_surface(turn_rad, up_m - step));
    const Vec3 out = vec3_norm(vec3_cross(across, up));
    return vec3_add(body_surface(turn_rad, up_m), vec3_scale(out, lift_m));
}

static Vec3 body_surface(float turn_rad, float up_m) {
    float m[3];
    shape_measure(BODY[0], SHAPE_COUNT(BODY), 4, up_m, m);
    const float ahead = cosf(turn_rad), aside = sinf(turn_rad);
    Vec3 at = { ahead * (ahead > 0 ? m[1] : m[2]), aside * m[0], up_m };
    if (ahead > 0) {
        const float to_side = fabsf(at.y) - BUST_ASIDE_M;
        const float across = to_side > 0
                                 ? shape_bell(to_side, 0.046f)
                                 : 1 - (1 - BUST_BETWEEN) * powf(-to_side / BUST_ASIDE_M, 2);
        const float over_m = up_m - BUST_UP_M;
        at.x += BUST_OUT_M * across * shape_bell(over_m, over_m > 0 ? 0.062f : 0.044f) *
                shape_smooth(0, 0.3f, ahead);
    }
    return at;
}

void hero_dress_cut(void) {
    cut_neck();
    cut_robe();
    cut_collar(COLLAR_INNER, 0);
    cut_collar(COLLAR_OUTER, 1);
    cut_belt(&SASH);
    cut_belt(&WAISTBAND);
    cut_plate();
    cut_knot();
}

void hero_dress_put(FormFitting *fit, const TrunkFrames *trunk) {
    form_put_between(fit, &trunk->chest, &trunk->head);
    for (int32_t i = 0; i < 5; i++) { /* robe, collars, sash, waistband */
        form_put_between(fit, &trunk->pelvis, &trunk->chest);
    }
    form_put_between(fit, &trunk->pelvis, &trunk->chest); /* the plate stands up her back */
    form_put(fit, &trunk->pelvis);
}

static void cut_neck(void) {
    Vec3 points[NECK_COLS * NECK_ROWS];
    float shares[NECK_COLS * NECK_ROWS];
    for (int32_t row = 0; row < NECK_ROWS; row++) {
        const float up_m =
            lerpf(NECK[0][0], NECK[SHAPE_COUNT(NECK) - 1][0], (float)row / (NECK_ROWS - 1));
        float m[4];
        shape_measure(NECK[0], SHAPE_COUNT(NECK), 5, up_m, m);
        for (int32_t col = 0; col < NECK_COLS; col++) {
            const float turn_rad = TAU_F * (float)col / NECK_COLS;
            const float ahead = cosf(turn_rad), aside = sinf(turn_rad);
            Vec3 at = { m[3] + ahead * (ahead > 0 ? m[1] : m[2]), aside * m[0], up_m };
            if (ahead > 0) {
                at.x += neck_relief(at.y, up_m) * shape_smooth(0, 0.4f, ahead);
            }
            points[col + row * NECK_COLS] = at;
            shares[col + row * NECK_COLS] = shape_smooth(STAND_NECK_M - 0.02f, 0.600f, up_m);
        }
    }
    const FormCut cut = { NECK_COLS, NECK_ROWS, true, STUFF_SKIN, HERO_FINE_LETTER, NULL };
    form_cut(&cut, points);
    form_set_shares(shares);
}

/* collar bones, the hollow between them, and the two muscles from there to behind her ears */
static float neck_relief(float left_m, float up_m) {
    const float aside_m = fabsf(left_m);
    const float bone_up_m = 0.462f + 0.16f * aside_m;
    const float bone = shape_bell(up_m - bone_up_m, 0.0065f) * shape_smooth(0.006f, 0.02f, aside_m);
    const float hollow = shape_bell(aside_m, 0.010f) * shape_bell(up_m - 0.470f, 0.010f);
    const float muscle_aside_m = 0.010f + 0.32f * (up_m - 0.470f);
    const float muscle = shape_bell(aside_m - muscle_aside_m, 0.0065f) *
                         shape_smooth(0.462f, 0.485f, up_m) * shape_smooth(0.60f, 0.55f, up_m);
    return 0.0050f * bone - 0.0055f * hollow + 0.0030f * muscle;
}

/* Two halves of cloth that lie over each other in front: from the edge of the left one round her
 * back to the edge of the right one. */
static void cut_robe(void) {
    Vec3 points[ROBE_COLS * ROBE_ROWS];
    const float top_m = COLLAR_EDGE[0][0];
    const float foot_m = COLLAR_EDGE[SHAPE_COUNT(COLLAR_EDGE) - 1][0];
    for (int32_t row = 0; row < ROBE_ROWS; row++) {
        const float down = (float)row / (ROBE_ROWS - 1);
        const float edge_up_m = lerpf(top_m, foot_m, down);
        const float edge_rad = edge_turn(edge_up_m);
        for (int32_t col = 0; col < ROBE_COLS; col++) {
            const float round = (float)col / (ROBE_COLS - 1);
            const float turn_rad = lerpf(edge_rad, TAU_F - edge_rad, round);
            /* behind her neck the cloth goes up to the collar */
            const float nape =
                shape_smooth(0.05f, 0.42f, fminf(round, 1 - round)) * shape_smooth(0.35f, 0, down);
            const float up_m = edge_up_m + (COLLAR_NAPE_UP_M - 0.006f - top_m) * nape;
            float lift_m = robe_lift(turn_rad, up_m);
            /* past the opening the right half lies under the left one */
            lift_m += round < 0.5f ? OVER_LEFT_M * shape_smooth(1.9f, 0.9f, turn_rad)
                                   : -0.002f * shape_smooth(TAU_F - 1.9f, TAU_F - 0.9f, turn_rad);
            /* pressed down under the collar, which would not hide it everywhere otherwise */
            const float under_collar =
                fmaxf(shape_smooth(0.075f, 0.045f, fminf(round, 1 - round)),
                      nape * shape_smooth(0.034f, 0.022f, COLLAR_NAPE_UP_M - up_m));
            lift_m -= 0.004f * under_collar;
            points[col + row * ROBE_COLS] = hero_dress_body(turn_rad, up_m, lift_m);
        }
    }
    const FormCut cut = { ROBE_COLS, ROBE_ROWS, false, STUFF_SHIRT, 1, NULL };
    form_cut(&cut, points);
    share_with_chest(points, ROBE_COLS * ROBE_ROWS);
}

/* how far round her the edge of the left half is at this height; of the right one the negative */
static float edge_turn(float up_m) {
    float left_m, m[3];
    shape_measure(COLLAR_EDGE[0], SHAPE_COUNT(COLLAR_EDGE), 2, up_m, &left_m);
    shape_measure(BODY[0], SHAPE_COUNT(BODY), 4, up_m, m);
    return asinf(clampf(left_m / m[0], -1, 1));
}

/* Folds: small tucks that go into the sash, long ones that run from the shoulders with the edges of
 * the opening, and the cloth hanging over the sash a little all round. */
static float robe_lift(float turn_rad, float up_m) {
    const float sash_up_m = SASH.up_m[0];
    const float near_sash = shape_smooth(0.33f, sash_up_m + 0.01f, up_m);
    const float wander = 0.8f * sinf(3 * turn_rad + 1) + 6 * (up_m - sash_up_m);
    const float tuck = TUCK_M * near_sash * sinf(TUCKS * turn_rad + wander);
    const float over_sash = 0.007f * shape_bell(up_m - sash_up_m - 0.016f, 0.020f);
    const float slant = cosf(turn_rad) > 0 ? fabsf(sinf(turn_rad)) * 0.15f : 0.15f;
    const float drape = 0.0022f * sinf(150 * (up_m - slant * 0.7f)) *
                        shape_smooth(0.47f, 0.42f, up_m) * shape_smooth(0.28f, 0.34f, up_m) *
                        shape_smooth(0.05f, 0.6f, fabsf(sinf(turn_rad)));
    const float under = shape_smooth(sash_up_m, sash_up_m - 0.02f, up_m); /* pressed flat there */
    return (tuck + drape) * (1 - under) + over_sash - 0.002f * under;
}

/* The collar goes from the sash on her left side up the right half, behind her neck and down the
 * left one, over the first. */
static void cut_collar(const Vec2 across[COLLAR_COLS], int32_t layer) {
    Vec3 points[COLLAR_COLS * COLLAR_ROWS];
    for (int32_t row = 0; row < COLLAR_ROWS; row++) {
        const float t = (float)row / (COLLAR_ROWS - 1);
        const Vec3 at = collar_way(t);
        const Vec3 along = vec3_norm(vec3_sub(collar_way(t + 0.01f), collar_way(t - 0.01f)));
        const float turn_rad = turn_on_body(at);
        const Vec3 out = vec3_norm(
            vec3_sub(hero_dress_body(turn_rad, at.z, 0.02f), hero_dress_body(turn_rad, at.z, 0)));
        const Vec3 away = vec3_cross(out, along); /* from the opening */
        /* folded narrower round her neck */
        const float wide = lerpf(COLLAR_NAPE_WIDE, 1, shape_smooth(0.12f, 0.42f, fabsf(t - 0.5f)));
        for (int32_t col = 0; col < COLLAR_COLS; col++) {
            const Vec3 on = vec3_add(at, vec3_scale(away, wide * across[col].x));
            /* back onto her body, which has curved away under it */
            const float in_sash = shape_smooth(SASH.up_m[0] + 0.012f, SASH.up_m[0] - 0.004f, on.z);
            float lift_m = lerpf(across[col].y + collar_layer(t), 0, in_sash);
            if (t < 0.5f) { /* where the right half is under the left one its collar lies flat */
                lift_m = lerpf(lift_m, UNDER_LEFT_M + 0.2f * across[col].y,
                               shape_smooth(CROSSING_UP_M, CROSSING_UP_M - 0.03f, on.z));
            }
            points[col + row * COLLAR_COLS] =
                hero_dress_body(turn_on_body(on), on.z, lift_m + robe_lift(turn_on_body(on), on.z));
        }
    }
    const FormCut cut = { COLLAR_COLS, COLLAR_ROWS, false, STUFF_COLLAR, 0.62f, NULL };
    form_cut(&cut, points);
    Vec2 places[COLLAR_COLS * COLLAR_ROWS]; /* those of the outer one begin at 1 */
    for (int32_t i = 0; i < COLLAR_COLS * COLLAR_ROWS; i++) {
        const float share = (float)(i % COLLAR_COLS) / (COLLAR_COLS - 1);
        places[i] = (Vec2){ (float)layer + share, (float)(i / COLLAR_COLS) / (COLLAR_ROWS - 1) };
    }
    form_set_places(places);
    share_with_chest(points, COLLAR_COLS * COLLAR_ROWS);
}

/* t 0..1: a third up the right edge, a third round her neck, a third down the left edge */
static Vec3 collar_way(float t) {
    const float at = clampf(t, 0, 1) * 2 - 1; /* -1 right at the sash .. 0 nape .. 1 left */
    const float side = at < 0 ? -1.0f : 1.0f, away = fabsf(at);
    const float top_m = COLLAR_EDGE[0][0], neck = 0.24f; /* this share goes round the neck */
    if (away < neck) {
        const float s = away / neck;
        const float turn_rad = lerpf(PI_F, edge_turn(top_m), s);
        const float up_m = lerpf(COLLAR_NAPE_UP_M, top_m, s * s * (3 - 2 * s));
        return hero_dress_body(side * turn_rad, up_m, 0);
    }
    const float s = (away - neck) / (1 - neck);
    const float up_m = lerpf(top_m, COLLAR_FOOT_UP_M, s);
    return hero_dress_body(side * edge_turn(up_m), up_m, 0);
}

/* the left end lies on the left half, and that on the right one with its collar */
static float collar_layer(float t) {
    return (OVER_LEFT_M + 0.0050f) * shape_smooth(0.55f, 0.75f, t) -
           0.0015f * shape_smooth(0.45f, 0.25f, t);
}

static float turn_on_body(Vec3 at) {
    float m[3];
    shape_measure(BODY[0], SHAPE_COUNT(BODY), 4, at.z, m);
    /* by the side alone in front, where the breast stands out of the oval */
    const float aside = clampf(at.y / m[0], -1, 1);
    if (at.x > 0.012f) {
        return asinf(aside);
    }
    return atan2f(at.y / m[0], at.x / (at.x > 0 ? m[1] : m[2]));
}

static void cut_belt(const Belt *belt) {
    Vec3 points[BELT_COLS * BELT_ROWS];
    for (int32_t row = 0; row < BELT_ROWS; row++) {
        const float down = (float)row / (BELT_ROWS - 1);
        const bool is_edge = row == 0 || row == BELT_ROWS - 1;
        for (int32_t col = 0; col < BELT_COLS; col++) {
            const float turn_rad = TAU_F * (float)col / BELT_COLS;
            /* the turns do not lie quite level */
            const float slant = 0.09f * sinf(turn_rad + 0.6f);
            const float fold = fabsf(sinf(PI_F * (float)belt->turns * (down + slant)));
            const float lift_m =
                is_edge ? -0.004f : belt->lift_m + belt->bulge_m * powf(fold, 0.5f);
            points[col + row * BELT_COLS] =
                hero_dress_body(turn_rad, lerpf(belt->up_m[0], belt->up_m[1], down), lift_m);
        }
    }
    const FormCut cut = { BELT_COLS, BELT_ROWS, true, belt->stuff, 0.8f, NULL };
    form_cut(&cut, points);
    share_with_chest(points, BELT_COLS * BELT_ROWS);
}

/* koshi-ita: the stiff plate at the back of the hakama, narrower at its top; once round its edge */
static void cut_plate(void) {
    Vec3 points[PLATE_COLS * PLATE_ROWS];
    for (int32_t row = 0; row < PLATE_ROWS; row++) {
        const float down = clampf(((float)row - 0.5f) / (PLATE_ROWS - 2), 0, 1);
        const float half_m = lerpf(0.058f, 0.086f, down), up_m = lerpf(0.262f, 0.168f, down);
        const bool is_edge = row == 0 || row == PLATE_ROWS - 1;
        for (int32_t col = 0; col < PLATE_COLS; col++) {
            const bool outside = col < PLATE_COLS / 2;
            const int32_t nth = outside ? col : PLATE_COLS - 1 - col;
            const float left_m = half_m * (1 - 2 * (float)nth / (PLATE_COLS / 2 - 1));
            const float turn_rad = PI_F - asinf(left_m / 0.118f);
            const float lift_m = is_edge ? 0.0175f : outside ? 0.0205f : 0.0145f;
            points[col + row * PLATE_COLS] = hero_dress_body(turn_rad, up_m, lift_m);
        }
    }
    const FormCut cut = { PLATE_COLS, PLATE_ROWS, true, STUFF_LEGGINGS, 0.7f, NULL };
    form_cut(&cut, points);
    share_with_chest(points, PLATE_COLS * PLATE_ROWS);
}

/* the tied sash under the plate: flat, wider than high */
static void cut_knot(void) {
    MeshRing rings[KNOT_ROWS];
    Vec3 points[KNOT_COLS * KNOT_ROWS];
    for (int32_t row = 0; row < KNOT_ROWS; row++) {
        const float turn = PI_F * (float)row / (KNOT_ROWS - 1);
        const float wide = fmaxf(powf(sinf(turn), 0.6f), 0.01f);
        const Vec3 at = vec3_add(DRESS_KNOT_M, (Vec3){ 0, -0.030f * cosf(turn), 0 });
        const float pinch = 1 - 0.35f * shape_bell(cosf(turn), 0.35f);
        rings[row] = shape_ring(at, (Vec3){ 0, 1, 0 }, (Vec3){ 0, 0, 1 },
                                (Vec2){ 0.022f * wide * pinch, 0.015f * wide });
    }
    mesh_net_round(rings, KNOT_ROWS, KNOT_COLS, points);
    const FormCut cut = { KNOT_COLS, KNOT_ROWS, true, STUFF_SASH, 0.6f, NULL };
    form_cut(&cut, points);
}

/* From the hips to the ribs the cloth goes over from the turning of the one to that of the other.
 */
static void share_with_chest(const Vec3 *points, int32_t count) {
    float shares[FORM_POINTS_MAX];
    for (int32_t i = 0; i < count; i++) {
        shares[i] = shape_smooth(0.12f, 0.30f, points[i].z);
    }
    form_set_shares(shares);
}
