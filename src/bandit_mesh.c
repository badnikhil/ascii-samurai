#include "bandit_mesh.h"

#include <assert.h>

#include "bandit_parts.h"
#include "hash.h"
#include "hero_shape.h"
#include "rotation.h"

#define SHIRT_COLS 24
#define LIMB_COLS 14
#define LIMB_ROWS 13
#define TAIL_COLS 28
#define TAIL_ROWS 9
#define OVER_LEG_M 0.122f /* the coat from the bone; the trousers reach 0.108 */
#define TORN_SALT 0x70f2u
#define LOCKS 22
#define FRINGE 7 /* of them fall over his face */

typedef struct { /* what makes the three different; shares and times are of her measures */
    BanditStuff shirt, trousers, collar, belt;
    float trunk, arm, leg;      /* how thick */
    float sleeve_end, sleeve_m; /* share of the arm from shoulder 0 over elbow 1 to wrist 2; its
                                   half width there */
    float wrap_from, wrap_to;   /* of the forearm, 1 .. 2 */
    float tails, torn;          /* the skirts of the coat: share of the leg; how ragged */
    float belt_m;               /* half its height */
} Dress;
static const Dress DRESS[BANDIT_KINDS] = {
    [BANDIT_THROWER] = { BANDIT_COAT, BANDIT_BLUE, BANDIT_CLOTH, BANDIT_BELT, 0.96f, 1.04f, 0.98f,
                         1.62f, 0.092f, 1.45f, 1.92f, 0.66f, 0.42f, 0.040f },
    [BANDIT_HEAVY] = { BANDIT_RUST, BANDIT_COAT, BANDIT_BELT, BANDIT_WRAP, 1.30f, 1.46f, 1.26f,
                       0.72f, 0.098f, 1.42f, 1.94f, 0.34f, 0.22f, 0.052f },
    [BANDIT_QUICK] = { BANDIT_BLUE, BANDIT_BLUE, BANDIT_CLOTH, BANDIT_RUST, 1.02f, 1.02f, 1.00f,
                       1.40f, 0.050f, 1.30f, 1.94f, 0.22f, 0.12f, 0.034f },
};

typedef struct {            /* a limb: its three joints and which way is where round each bone */
    Vec3 joint[3], side[2]; /* unit, across the bone */
} Limb;

static void add_shirt(BanditFigure *f, const Dress *dress);
static void add_sleeve(BanditFigure *f, int32_t side, const Dress *dress);
static void smooth_shoulder(BanditFigure *f, int32_t first, int32_t side);
static void add_collar(BanditFigure *f, const Dress *dress);
static void add_belt(BanditFigure *f, const Dress *dress);
static void add_tails(BanditFigure *f, const Dress *dress);
static Vec3 off_legs(const Limb leg[SIDE_COUNT], Vec3 at, float least_m);
static void add_arm(BanditFigure *f, int32_t side, const Dress *dress);
static void add_leg(BanditFigure *f, int32_t side, const Dress *dress);
static void add_foot(BanditFigure *f, int32_t side);
static void add_head(BanditFigure *f);
static void add_face(BanditFigure *f);
static void add_long_hair(BanditFigure *f);
static void lock_before(const BanditFigure *f, float aside, float own, Vec3 way[5]);
static void lock_behind(const BanditFigure *f, float turn, Vec2 own, Vec3 way[5]);
static void add_hood(BanditFigure *f);
static void add_mask(BanditFigure *f);
static void add_egg(BanditFigure *f, Vec3 at, Vec3 half_m, BanditStuff stuff);
static Limb arm_of(const BanditFigure *f, int32_t side);
static Limb leg_of(const BanditFigure *f, int32_t side);
static Vec3 limb_at(const Limb *limb, float share);
static Hoop limb_hoop(const Limb *limb, float share, Vec2 half_m);
static void add_limb(BanditFigure *f, const Limb *limb, const NetCut *cut, const float (*table)[2],
                     float times);
static Vec3 swung(const BanditFigure *f, Swing which, float ahead, float left);
static Vec3 on_chest(const BanditFigure *f, Vec3 at);
static Vec3 on_hips(const BanditFigure *f, Vec3 at);
static Vec3 on_head(const BanditFigure *f, Vec3 at);

void bandit_mesh_add(SolidMesh *mesh, const Bandit *bandit, Vec3 origin, float alpha) {
    const Dress *dress = &DRESS[bandit->kind];
    BanditFigure f = { .mesh = mesh,
                       .man = bandit,
                       .pose = body_pose_at(&bandit->body, alpha),
                       .origin = origin,
                       .alpha = alpha,
                       .size = bandit_build(bandit->kind).hip_m / HIP_HEIGHT_M,
                       .part = BANDIT_FIRST_PART + BANDIT_PARTS_EACH * (int32_t)bandit->kind };
    add_shirt(&f, dress);
    add_collar(&f, dress);
    add_belt(&f, dress);
    add_tails(&f, dress);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        add_arm(&f, side, dress);
        add_leg(&f, side, dress);
        add_foot(&f, side);
    }
    add_head(&f);
    bandit_swords(&f);
    assert(f.part <= BANDIT_FIRST_PART + BANDIT_PARTS_EACH * ((int32_t)bandit->kind + 1));
}

/* `weave` is of the measures at rest, so that no letter changes its place when he moves. */
void bandit_net(BanditFigure *f, const NetCut *cut, const Vec3 *points) {
    Vec3 near[HOOPS_MAX * TAIL_COLS];
    assert(cut->rows * cut->cols <= HOOPS_MAX * TAIL_COLS);
    for (int32_t i = 0; i < cut->rows * cut->cols; i++) {
        near[i] = vec3_sub(points[i], f->origin);
    }
    const int32_t first = f->mesh->vertex_count;
    mesh_add_net(f->mesh, &(MeshNet){ .points = near,
                                      .cols = cut->cols,
                                      .rows = cut->rows,
                                      .closed = true,
                                      .stuff = (uint8_t)cut->stuff });
    for (int32_t i = first; i < f->mesh->vertex_count; i++) {
        MeshVertex *vertex = &f->mesh->vertices[i];
        vertex->weave = (Vec3){ vertex->place.x, vertex->place.y * cut->long_m, cut->round_m };
        vertex->place.y += cut->mark;
        vertex->part = (uint8_t)f->part;
    }
    f->part++;
}

void bandit_pipe(BanditFigure *f, const NetCut *cut, const Hoop *hoops) {
    MeshRing rings[HOOPS_MAX];
    Vec3 points[HOOPS_MAX * TAIL_COLS];
    assert(cut->rows <= HOOPS_MAX && cut->cols <= TAIL_COLS);
    for (int32_t i = 0; i < cut->rows; i++) {
        const Vec3 along =
            vec3_sub(hoops[i < cut->rows - 1 ? i + 1 : i].at, hoops[i > 0 ? i - 1 : i].at);
        rings[i] = shape_ring(hoops[i].at, along, hoops[i].side, hoops[i].half_m);
    }
    mesh_net_round(rings, cut->rows, cut->cols, points);
    bandit_net(f, cut, points);
}

Vec3 bandit_turned(Vec3 v, Vec3 from, Vec3 to) {
    const Vec3 axis = vec3_cross(from, to);
    const float sine = vec3_len(axis);
    if (sine < 1e-5f) {
        return v;
    }
    return rotation_apply(vec3_scale(axis, atan2f(sine, vec3_dot(from, to)) / sine), v);
}

/* One garment: the trunk and both sleeves are one part to the shaders, of one cloth, so nothing
 * draws a line round the armhole. */
static void add_shirt(BanditFigure *f, const Dress *dress) {
    /* metres up from the waist (from the pelvis for the last three), half the width and the depth
     */
    static const float SHAPE[][3] = {
        { 0.292f, 0.050f, 0.054f }, { 0.262f, 0.084f, 0.070f }, { 0.225f, 0.138f, 0.092f },
        { 0.170f, 0.162f, 0.110f }, { 0.090f, 0.158f, 0.116f }, { 0.010f, 0.146f, 0.108f },
        { 0.160f, 0.146f, 0.108f }, { 0.080f, 0.160f, 0.120f }, { 0.000f, 0.166f, 0.126f },
    };
    enum { ROWS = SHAPE_COUNT(SHAPE), ON_CHEST = 6 };
    const BodyAxes *chest = &f->pose.axes[TURNS_WITH_CHEST];
    const BodyAxes *hips = &f->pose.axes[TURNS_WITH_PELVIS];
    const float broad = bandit_build(f->man->kind).half_shoulders_m / HALF_SHOULDERS_M;
    Hoop hoops[ROWS];
    for (int32_t i = 0; i < ROWS; i++) {
        const bool up = i < ON_CHEST;
        const Vec3 from = f->pose.joint[up ? JOINT_WAIST : JOINT_PELVIS];
        const float wide = up && i > 1 ? lerpf(dress->trunk * f->size, broad, i < 4 ? 0.8f : 0.4f)
                                       : dress->trunk * f->size;
        hoops[i] =
            (Hoop){ vec3_add(from, vec3_scale((up ? chest : hips)->up, SHAPE[i][0] * f->size)),
                    vec3_scale((up ? chest : hips)->left, -1),
                    { SHAPE[i][1] * wide, SHAPE[i][2] * dress->trunk * f->size } };
    }
    const int32_t part = f->part;
    bandit_pipe(f, &(NetCut){ ROWS, SHIRT_COLS, dress->shirt, 0.56f, 0.92f, BANDIT_MARK_TRUNK },
                hoops);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        f->part = part;
        const int32_t first = f->mesh->vertex_count;
        add_sleeve(f, side, dress);
        smooth_shoulder(f, first, side);
    }
}

/* From the neck over the shoulder down the arm in one curve. It begins as deep as the trunk is. */
static void add_sleeve(BanditFigure *f, int32_t side, const Dress *dress) {
    enum { ROWS = 20, WAY = 8, OUTSIDE = ROWS - 2 };
    /* along the way 0 .. 1: half its height, and its depth against the trunk's (0) or itself (1) */
    const Limb arm = arm_of(f, side);
    const float s = f->size, thick = 0.5f * (1 + dress->arm), out = side_sign(side);
    const float broad = bandit_build(f->man->kind).half_shoulders_m / HALF_SHOULDERS_M;
    const float end = dress->sleeve_end, end_m = dress->sleeve_m * s;
    const Vec3 way[WAY] = {
        on_chest(f, (Vec3){ 0, 0.040f * out, -0.050f }),
        on_chest(f, (Vec3){ 0, 0.095f * out * broad / s, -0.066f }),
        vec3_add(limb_at(&arm, 0.10f), vec3_scale(f->pose.axes[TURNS_WITH_CHEST].up, -0.012f * s)),
        limb_at(&arm, 0.10f + 0.20f * (end - 0.10f)),
        limb_at(&arm, 0.10f + 0.40f * (end - 0.10f)),
        limb_at(&arm, 0.10f + 0.60f * (end - 0.10f)),
        limb_at(&arm, 0.10f + 0.80f * (end - 0.10f)),
        limb_at(&arm, end),
    };
    const Vec3 up = f->pose.axes[TURNS_WITH_CHEST].up;
    Hoop hoops[ROWS];
    for (int32_t i = 0; i < OUTSIDE; i++) {
        const float t = (float)i / (OUTSIDE - 1), on_arm = shape_smooth(0.10f, 0.34f, t);
        const float share = fmaxf((t * (WAY - 1) - 2) / (WAY - 3), 0) * end;
        const float upper_m = lerpf(0.052f, 0.064f, on_arm) * thick * s;
        const float half_m = lerpf(upper_m, end_m, shape_smooth(0.45f, 1, t));
        const float deep_m =
            lerpf(0.080f * dress->trunk * s, half_m, shape_smooth(0.05f, 0.42f, t));
        const Vec3 bone = vec3_lerp(arm.side[0], arm.side[1], shape_smooth(0.8f, 1.2f, share));
        hoops[i] =
            (Hoop){ shape_way(way, WAY, t), vec3_lerp(up, bone, on_arm), { half_m, deep_m } };
    }
    /* a wide cuff hangs */
    const Vec3 hangs = vec3_scale(vec3_lerp(f->man->swing_prev[SWING_CUFF + side],
                                            f->man->swing[SWING_CUFF + side], f->alpha),
                                  shape_smooth(0.05f, 0.10f, dress->sleeve_m) * 0.55f);
    for (int32_t i = 0; i < OUTSIDE; i++) {
        const float t = (float)i / (OUTSIDE - 1);
        hoops[i].at = vec3_add(hoops[i].at, vec3_scale(hangs, shape_smooth(0.55f, 1, t)));
    }
    /* over its edge and back inside */
    hoops[ROWS - 2] = limb_hoop(&arm, end - 0.01f, (Vec2){ 0.93f * end_m, 0.93f * end_m });
    hoops[ROWS - 1] = limb_hoop(&arm, end - 0.22f, (Vec2){ 0.80f * end_m, 0.80f * end_m });
    hoops[ROWS - 2].at = vec3_add(hoops[ROWS - 2].at, hangs);
    hoops[ROWS - 1].at = vec3_add(hoops[ROWS - 1].at, vec3_scale(hangs, 0.5f));
    bandit_pipe(f, &(NetCut){ ROWS, SHIRT_COLS, dress->shirt, 0.70f, 0.46f, 0 }, hoops);
}

/* Where the sleeve comes out of the trunk its light goes over into that of the trunk: the way it
 * faces is that of the breast or the back under it, and changes along the shoulder. */
static void smooth_shoulder(BanditFigure *f, int32_t first, int32_t side) {
    const BodyAxes *chest = &f->pose.axes[TURNS_WITH_CHEST];
    const Vec3 waist = vec3_sub(f->pose.joint[JOINT_WAIST], f->origin);
    const float shoulder_m = bandit_build(f->man->kind).half_shoulders_m;
    for (int32_t i = first; i < f->mesh->vertex_count; i++) {
        MeshVertex *vertex = &f->mesh->vertices[i];
        const Vec3 off = vec3_sub(vertex->pos, waist);
        const float out_m = vec3_dot(off, chest->left) * side_sign(side);
        const float share = shape_smooth(shoulder_m + 0.045f, shoulder_m - 0.030f, out_m);
        const float ahead = vec3_dot(off, chest->fwd) / (0.10f * 0.10f);
        const float beside = vec3_dot(off, chest->left) / (0.17f * 0.17f);
        const float up_m = vec3_dot(off, chest->up);
        const Vec3 trunk = vec3_norm(
            vec3_add(vec3_add(vec3_scale(chest->fwd, ahead), vec3_scale(chest->left, beside)),
                     vec3_scale(chest->up, 14 * shape_smooth(0.18f, 0.27f, up_m))));
        vertex->normal = vec3_norm(vec3_lerp(vertex->normal, trunk, 0.85f * share));
    }
}

/* two bands from the nape round the neck, his left one over the right */
static void add_collar(BanditFigure *f, const Dress *dress) {
    static const Vec3 BAND[] = { { -0.066f, 0.016f, 0.026f },
                                 { -0.006f, 0.066f, 0.012f },
                                 { 0.085f, 0.056f, -0.040f },
                                 { 0.114f, 0.016f, -0.130f },
                                 { 0.119f, -0.040f, -0.230f } };
    const Vec3 under = { 0.112f, -0.098f, 0.150f }; /* the belt, from the pelvis */
    enum { ROWS = 16, WAY = SHAPE_COUNT(BAND) + 1 };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float over_m = side == SIDE_LEFT ? 0.007f : 0;
        Vec3 way[WAY];
        for (int32_t i = 0; i < SHAPE_COUNT(BAND); i++) {
            const float deep = i > 0 ? dress->trunk : 1;
            way[i] =
                on_chest(f, (Vec3){ BAND[i].x * deep + over_m, BAND[i].y * side_sign(side) * deep,
                                    BAND[i].z + 0.06f * fmaxf(dress->trunk - 1, 0) });
        }
        way[WAY - 1] = on_hips(f, (Vec3){ under.x * dress->trunk + over_m,
                                          under.y * side_sign(side) * dress->trunk, under.z });
        Hoop hoops[ROWS];
        for (int32_t i = 0; i < ROWS; i++) {
            hoops[i] = (Hoop){ shape_way(way, WAY, (float)i / (ROWS - 1)),
                               vec3_scale(f->pose.axes[TURNS_WITH_CHEST].left, -1),
                               { 0.027f * f->size, 0.0075f * f->size } };
        }
        bandit_pipe(f, &(NetCut){ ROWS, 8, dress->collar, 0.52f, 0.15f, 0 }, hoops);
    }
}

static void add_belt(BanditFigure *f, const Dress *dress) {
    static const float BULGE_M[5] = { -0.004f, 0.012f, 0.016f, 0.012f, -0.004f };
    const float s = f->size;
    Hoop hoops[5];
    for (int32_t i = 0; i < 5; i++) {
        const float down = (float)(i - 2) / 2;
        hoops[i] = (Hoop){ on_hips(f, (Vec3){ 0, 0, 0.110f - down * dress->belt_m }),
                           vec3_scale(f->pose.axes[TURNS_WITH_PELVIS].left, -1),
                           { 0.156f * s * dress->trunk + BULGE_M[i],
                             0.117f * s * dress->trunk + BULGE_M[i] } };
    }
    bandit_pipe(f, &(NetCut){ 5, SHIRT_COLS, dress->belt, 2.4f * dress->belt_m, 0.95f, 0 }, hoops);
}

/* The skirts of the coat go round both legs and follow them, each column that leg it is nearer to;
 * their hem is torn. */
static void add_tails(BanditFigure *f, const Dress *dress) {
    const Limb leg[SIDE_COUNT] = { leg_of(f, SIDE_LEFT), leg_of(f, SIDE_RIGHT) };
    const BodyAxes *hips = &f->pose.axes[TURNS_WITH_PELVIS];
    const Vec3 down = vec3_scale(hips->up, -1);
    const float thick = dress->trunk * f->size;
    Vec3 points[TAIL_ROWS * TAIL_COLS];
    for (int32_t col = 0; col < TAIL_COLS; col++) {
        const float turn = TAU_F * (float)col / TAIL_COLS, right = cosf(turn), ahead = sinf(turn);
        const float with_right = shape_smooth(-0.75f, 0.75f, right);
        const uint32_t kind = (uint32_t)f->man->kind;
        const float tear = hash_unit(col, (int32_t)kind, TORN_SALT);
        const float long_ = dress->tails * (1 - dress->torn * tear * tear);
        const Vec3 out = vec3_add(vec3_scale(hips->left, -right * 0.112f * thick),
                                  vec3_scale(hips->fwd, ahead * 0.128f * thick));
        const Vec3 loose = swung(f, SWING_COAT, ahead, -right);
        for (int32_t row = 0; row < TAIL_ROWS; row++) {
            const float t = (float)row / (TAIL_ROWS - 1), at = 2 * long_ * t; /* 1 at the knee */
            Vec3 place = { 0, 0, 0 };
            for (int32_t side = 0; side < SIDE_COUNT; side++) {
                const float share = side == SIDE_RIGHT ? with_right : 1 - with_right;
                const Limb *own = &leg[side];
                const Vec3 bone = vec3_norm(vec3_sub(own->joint[1], own->joint[0]));
                const Vec3 turned = bandit_turned(out, down, bone);
                const Vec3 off =
                    vec3_scale(vec3_lerp(out, turned, shape_smooth(0, 0.35f, at)), 1 + 0.24f * t);
                place = vec3_add(place, vec3_scale(vec3_add(limb_at(own, at), off), share));
            }
            /* it begins under the belt */
            const Vec3 waist = on_hips(
                f, (Vec3){ ahead * 0.112f * dress->trunk, -right * 0.150f * dress->trunk, 0.100f });
            place = vec3_add(place, vec3_scale(loose, at * at * (0.8f + 0.4f * tear)));
            const Vec3 hangs = vec3_lerp(waist, place, shape_smooth(0, 0.30f, t));
            points[col + row * TAIL_COLS] = off_legs(
                leg, hangs, OVER_LEG_M * dress->leg * f->size * shape_smooth(0.1f, 0.5f, t));
        }
    }
    bandit_net(
        f, &(NetCut){ TAIL_ROWS, TAIL_COLS, dress->shirt, 0.1f + dress->tails * 0.88f, 1.0f, 0 },
        points);
}

/* A place in the coat comes out of the legs, by the shortest way out of both. */
static Vec3 off_legs(const Limb leg[SIDE_COUNT], Vec3 at, float least_m) {
    for (int32_t i = 0; i < 2 * SIDE_COUNT; i++) {
        const Vec3 *joint = leg[i / 2].joint + i % 2;
        const Vec3 bone = vec3_sub(joint[1], joint[0]), from = vec3_sub(at, joint[0]);
        const float share = clampf(vec3_dot(from, bone) / vec3_dot(bone, bone), 0, 1);
        const Vec3 off = vec3_sub(from, vec3_scale(bone, share));
        const float far_m = fmaxf(vec3_len(off), 1e-4f);
        at = vec3_add(at, vec3_scale(off, fmaxf(least_m - far_m, 0) / far_m));
    }
    return at;
}

static void add_arm(BanditFigure *f, int32_t side, const Dress *dress) {
    static const float ARM[LIMB_ROWS][2] = {
        { 0.10f, 0.046f },  { 0.30f, 0.050f }, { 0.50f, 0.049f },  { 0.70f, 0.043f },
        { 0.88f, 0.039f },  { 1.00f, 0.040f }, { 1.12f, 0.044f },  { 1.28f, 0.045f },
        { 1.45f, 0.041f },  { 1.62f, 0.035f }, { 1.78f, 0.0285f }, { 1.92f, 0.0235f },
        { 2.00f, 0.0170f },
    };
    static const float WRAP[6][2] = { { 0.0f, 0.90f }, { 0.02f, 1.07f }, { 0.3f, 1.09f },
                                      { 0.7f, 1.09f }, { 0.98f, 1.08f }, { 1.0f, 0.90f } };
    Limb arm = arm_of(f, side);
    arm.joint[2] = bandit_hand(f, side); /* the wrist of the hand as it is drawn */
    add_limb(f, &arm, &(NetCut){ LIMB_ROWS, LIMB_COLS, BANDIT_SKIN, 0.56f, 0.26f, 0 }, ARM,
             dress->arm);
    float wrap[6][2];
    for (int32_t i = 0; i < 6; i++) {
        const float at = lerpf(dress->wrap_from, dress->wrap_to, WRAP[i][0]);
        float thick_m;
        const float *table = ARM[0];
        shape_measure(table, LIMB_ROWS, 2, at, &thick_m);
        wrap[i][0] = at;
        wrap[i][1] = thick_m * WRAP[i][1];
    }
    add_limb(f, &arm, &(NetCut){ 6, LIMB_COLS, BANDIT_WRAP, 0.14f, 0.24f, 0 }, wrap, dress->arm);
}

/* wide trousers, drawn in below the knee, and shins bound with cloth */
static void add_leg(BanditFigure *f, int32_t side, const Dress *dress) {
    static const float TROUSER[LIMB_ROWS][2] = {
        { -0.16f, 0.060f }, { -0.04f, 0.098f }, { 0.12f, 0.108f }, { 0.35f, 0.108f },
        { 0.60f, 0.103f },  { 0.85f, 0.098f },  { 1.00f, 0.098f }, { 1.14f, 0.096f },
        { 1.26f, 0.086f },  { 1.34f, 0.068f },  { 1.38f, 0.052f }, { 1.40f, 0.050f },
        { 1.41f, 0.030f },
    };
    static const float SHIN[LIMB_ROWS][2] = {
        { 1.10f, 0.050f }, { 1.20f, 0.055f }, { 1.30f, 0.058f }, { 1.40f, 0.057f },
        { 1.50f, 0.053f }, { 1.60f, 0.047f }, { 1.70f, 0.042f }, { 1.80f, 0.038f },
        { 1.88f, 0.036f }, { 1.94f, 0.037f }, { 1.98f, 0.038f }, { 2.02f, 0.036f },
        { 2.06f, 0.028f },
    };
    const Limb leg = leg_of(f, side);
    add_limb(f, &leg, &(NetCut){ LIMB_ROWS, SHIRT_COLS, dress->trousers, 0.64f, 0.64f, 0 }, TROUSER,
             dress->leg);
    add_limb(f, &leg, &(NetCut){ LIMB_ROWS, LIMB_COLS, BANDIT_WRAP, 0.38f, 0.30f, 0 }, SHIN,
             dress->leg);
}

/* dark split socks in sandals: enough for feet that nobody looks at */
static void add_foot(BanditFigure *f, int32_t side) {
    const Vec3 ankle = f->pose.joint[JOINT_ANKLE + side], ball = f->pose.joint[JOINT_BALL + side];
    const Vec3 toe = f->pose.joint[JOINT_TOE + side];
    const Vec3 ahead = vec3_norm(vec3_sub(toe, ball));
    const Vec3 shin = vec3_sub(f->pose.joint[JOINT_KNEE + side], ankle);
    /* square to the foot, on the side of the shin */
    const Vec3 up = vec3_norm(vec3_sub(shin, vec3_scale(ahead, vec3_dot(shin, ahead))));
    const Vec3 right = vec3_cross(ahead, up);
    const float s = f->size;
    const Vec3 heel = vec3_add(ankle, vec3_scale(up, -0.030f * s));
    const Vec3 lift = vec3_scale(up, 0.022f * s);
    const Hoop foot[7] = {
        { vec3_sub(heel, vec3_scale(ahead, 0.066f * s)), right, { 0.004f, 0.004f } },
        { vec3_sub(heel, vec3_scale(ahead, 0.050f * s)), right, { 0.031f * s, 0.031f * s } },
        { heel, right, { 0.036f * s, 0.038f * s } },
        { vec3_lerp(heel, vec3_add(ball, lift), 0.45f), right, { 0.038f * s, 0.034f * s } },
        { vec3_add(ball, lift), right, { 0.046f * s, 0.022f * s } },
        { vec3_lerp(ball, vec3_add(toe, lift), 0.75f), right, { 0.040f * s, 0.016f * s } },
        { vec3_add(toe, vec3_scale(lift, 0.6f)), right, { 0.004f, 0.004f } },
    };
    bandit_pipe(f, &(NetCut){ 7, LIMB_COLS, BANDIT_BELT, 0.27f, 0.24f, 0 }, foot);
}

static void add_head(BanditFigure *f) {
    const BanditKind kind = f->man->kind;
    const float thick = (kind == BANDIT_HEAVY ? 1.35f : 1.08f) * f->size;
    const Vec3 side = vec3_scale(f->pose.axes[TURNS_WITH_HEAD].left, -1);
    const Hoop neck[3] = {
        { on_head(f, (Vec3){ -0.012f, 0, -0.045f }), side, { 0.050f * thick, 0.054f * thick } },
        { vec3_lerp(on_head(f, (Vec3){ -0.012f, 0, -0.045f }), on_chest(f, (Vec3){ 0, 0, -0.02f }),
                    0.55f),
          side,
          { 0.050f * thick, 0.054f * thick } },
        { on_chest(f, (Vec3){ 0, 0, -0.045f }), side, { 0.062f * thick, 0.062f * thick } },
    };
    bandit_pipe(f, &(NetCut){ 3, LIMB_COLS, BANDIT_SKIN, 0.12f, 0.34f, 0 }, neck);
    add_face(f);
    if (kind == BANDIT_QUICK) {
        add_hood(f);
        add_mask(f);
        return;
    }
    add_egg(f, (Vec3){ -0.006f, 0, 0.034f }, (Vec3){ 0.090f, 0.097f, 0.102f }, BANDIT_HAIR);
    if (kind == BANDIT_HEAVY) { /* a knot on top, a thick beard */
        add_egg(f, (Vec3){ -0.070f, 0, 0.128f }, (Vec3){ 0.026f, 0.046f, 0.024f }, BANDIT_HAIR);
        add_egg(f, (Vec3){ 0.022f, 0, -0.088f }, (Vec3){ 0.073f, 0.079f, 0.054f }, BANDIT_HAIR);
        return;
    }
    add_long_hair(f);
}

/* A lean hard face: brows that stand over deep sockets, a nose, cheekbones, a jaw. Its front is at
 * place.x 0.25, its middle at place.y 0.5; the paint (bandit_face) lies by the same numbers. */
static void add_face(BanditFigure *f) {
    enum { ROWS = 28, COLS = 28 };
    const bool is_broad = f->man->kind == BANDIT_HEAVY;
    const BodyAxes *head = &f->pose.axes[TURNS_WITH_HEAD];
    Vec3 points[ROWS * COLS];
    for (int32_t row = 0; row < ROWS; row++) {
        const float turn = PI_F * (0.004f + 0.992f * (float)row / (ROWS - 1));
        const float up_m = 0.118f * cosf(turn), wide = sinf(turn);
        const float jaw = shape_smooth(-0.02f, -0.10f, up_m) * (is_broad ? 0.02f : 0.14f);
        for (int32_t col = 0; col < COLS; col++) {
            const float round_ = TAU_F * (float)col / COLS, front = sinf(round_);
            const float right_m = 0.079f * cosf(round_) * wide * (1 + 0.10f * is_broad - jaw);
            const float ahead_m = 0.094f * front * powf(wide, 0.85f), off_m = fabsf(right_m);
            float out_m = 0;
            if (front > 0) {
                const float brow =
                    shape_bell(up_m - 0.022f, 0.010f) * shape_smooth(0.066f, 0.040f, off_m);
                const float socket =
                    shape_bell(up_m - 0.002f, 0.013f) * shape_bell(off_m - 0.031f, 0.018f);
                const float nose = shape_bell(off_m, 0.0095f) *
                                   shape_smooth(-0.046f, -0.034f, up_m) *
                                   shape_smooth(0.026f, -0.030f, up_m);
                const float cheek =
                    shape_bell(up_m + 0.026f, 0.016f) * shape_bell(off_m - 0.050f, 0.017f);
                const float hollow =
                    shape_bell(up_m + 0.062f, 0.020f) * shape_bell(off_m - 0.044f, 0.016f);
                const float lips = shape_bell(up_m + 0.062f, 0.010f) * shape_bell(off_m, 0.022f);
                const float chin = shape_bell(up_m + 0.096f, 0.014f) * shape_bell(off_m, 0.022f);
                out_m = 0.006f * brow - 0.013f * socket + 0.024f * nose + 0.006f * cheek -
                        0.007f * hollow + 0.004f * lips + 0.010f * chin;
            }
            points[col + row * COLS] =
                vec3_add(f->pose.joint[JOINT_HEAD],
                         body_axes_vector(head, (Vec3){ ahead_m + out_m, -right_m, up_m }));
        }
    }
    bandit_net(f, &(NetCut){ ROWS, COLS, BANDIT_FACE, 0.37f, 0.50f, 0 }, points);
}

/* Loose locks from the crown over face, shoulders and back. They lie on his body, whichever way
 * that lies. */
static void add_long_hair(BanditFigure *f) {
    enum { ROWS = 11 };
    const int32_t part = f->part;
    for (int32_t i = 0; i < LOCKS; i++) {
        const float own = hash_unit(i, 3, TORN_SALT), other = hash_unit(i, 4, TORN_SALT) - 0.5f;
        Vec3 way[5];
        if (i < FRINGE) {
            lock_before(f, ((float)i + 0.5f + other) / FRINGE * 2 - 1, own, way);
        } else { /* round from beside one eye over the nape to beside the other */
            const float share = (float)(i - FRINGE) / (LOCKS - FRINGE - 1);
            lock_behind(f, lerpf(-2.3f, 2.3f, share) + 0.10f * other, (Vec2){ own, other }, way);
        }
        const float widest_m = i < FRINGE ? lerpf(0.005f, 0.011f, own) : lerpf(0.014f, 0.027f, own);
        Hoop hoops[ROWS];
        for (int32_t row = 0; row < ROWS; row++) {
            const float t = (float)row / (ROWS - 1);
            const float wide_m =
                widest_m * (0.6f + 0.4f * shape_smooth(0, 0.3f, t)) * (1 - 0.95f * t * t * t);
            const Vec3 at = shape_way(way, 5, t);
            const Vec3 middle = vec3_lerp(on_head(f, (Vec3){ -0.03f, 0, 0 }),
                                          on_chest(f, (Vec3){ 0, 0, -0.2f }), i < FRINGE ? 0 : t);
            /* flat on him */
            const Vec3 down = vec3_sub(shape_way(way, 5, fminf(t + 0.1f, 1)),
                                       shape_way(way, 5, fmaxf(t - 0.1f, 0)));
            hoops[row] =
                (Hoop){ at, vec3_cross(down, vec3_sub(at, middle)), { wide_m, 0.38f * wide_m } };
        }
        f->part = part; /* one head of hair */
        bandit_pipe(f, &(NetCut){ ROWS, 8, BANDIT_HAIR, 0.5f, 0.10f, 0 }, hoops);
    }
}

/* from the parting over brow and cheek; aside: -1 .. 1 */
static void lock_before(const BanditFigure *f, float aside, float own, Vec3 way[5]) {
    const float low_m = lerpf(-0.010f, -0.130f, own), out = 0.074f * aside;
    way[0] = on_head(f, (Vec3){ 0.010f, 0.3f * out, 0.134f });
    way[1] = on_head(f, (Vec3){ 0.082f - 0.030f * aside * aside, 0.7f * out, 0.088f });
    way[2] = on_head(f, (Vec3){ 0.108f - 0.040f * aside * aside, out, 0.040f });
    way[3] = on_head(f, (Vec3){ 0.112f - 0.044f * aside * aside, 1.12f * out, 0.5f * low_m });
    way[4] = on_head(f, (Vec3){ 0.104f - 0.044f * aside * aside, 1.02f * out, low_m });
    const Vec3 loose = swung(f, SWING_HAIR, 1, aside);
    way[3] = vec3_add(way[3], vec3_scale(loose, 0.15f));
    way[4] = vec3_add(way[4], vec3_scale(loose, 0.40f));
}

/* turn: 0 at the nape, above 0 to his left */
static void lock_behind(const BanditFigure *f, float turn, Vec2 own, Vec3 way[5]) {
    const float back = cosf(turn), left = sinf(turn);
    const float long_m = lerpf(0.14f, 0.40f, own.x) * (back > -0.2f ? 1 : 0.6f),
                wave_m = 0.034f * own.y;
    way[0] = on_head(f, (Vec3){ -0.020f - 0.020f * back, 0.020f * left, 0.134f });
    way[1] = on_head(f, (Vec3){ -0.020f - 0.098f * back, 0.090f * left, 0.050f });
    way[2] = on_head(f, (Vec3){ -0.022f - 0.104f * back + wave_m, 0.097f * left, -0.070f });
    way[3] = on_chest(f, (Vec3){ -0.020f - 0.116f * back - wave_m, (0.112f + wave_m) * left,
                                 -0.035f - 0.25f * long_m });
    way[4] = on_chest(
        f, (Vec3){ -0.030f - 0.126f * back + wave_m, (0.122f + 2 * wave_m) * left, -long_m });
    const Vec3 loose = swung(f, SWING_HAIR, -back, left);
    const float whole = long_m / 0.30f * (0.8f + 0.4f * (own.y + 0.5f));
    way[2] = vec3_add(way[2], vec3_scale(loose, 0.10f * whole));
    way[3] = vec3_add(way[3], vec3_scale(loose, 0.40f * whole));
    way[4] = vec3_add(way[4], vec3_scale(loose, whole));
}

/* a tight cloth over head and neck that leaves the eyes free, its knot and two ends at the nape */
static void add_hood(BanditFigure *f) {
    const int32_t part = f->part;
    add_egg(f, (Vec3){ -0.012f, 0, 0.054f }, (Vec3){ 0.093f, 0.100f, 0.086f }, BANDIT_CLOTH);
    f->part = part; /* one cloth */
    add_egg(f, (Vec3){ -0.030f, 0, -0.034f }, (Vec3){ 0.090f, 0.086f, 0.096f }, BANDIT_CLOTH);
    f->part = part;
    add_egg(f, (Vec3){ -0.122f, 0, 0.012f }, (Vec3){ 0.024f, 0.020f, 0.022f }, BANDIT_CLOTH);
    enum { ROWS = 9 };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float out = side_sign(side), long_m = side == SIDE_LEFT ? 0.27f : 0.20f;
        Vec3 way[4] = { on_head(f, (Vec3){ -0.118f, 0.006f * out, 0.012f }),
                        on_head(f, (Vec3){ -0.160f, 0.026f * out, -0.020f }),
                        on_chest(f, (Vec3){ -0.170f, 0.046f * out, 0.050f - 0.5f * long_m }),
                        on_chest(f, (Vec3){ -0.158f, 0.062f * out, 0.050f - long_m }) };
        const Vec3 loose = swung(f, SWING_HAIR, -1, 0.3f * out);
        way[2] = vec3_add(way[2], vec3_scale(loose, 0.5f));
        way[3] = vec3_add(way[3], vec3_scale(loose, 1.2f));
        Hoop hoops[ROWS];
        for (int32_t i = 0; i < ROWS; i++) {
            const float t = (float)i / (ROWS - 1);
            hoops[i] = (Hoop){ shape_way(way, 4, t),
                               f->pose.axes[TURNS_WITH_CHEST].left,
                               { lerpf(0.010f, 0.026f, t), 0.0045f } };
        }
        f->part = part + 1;
        bandit_pipe(f, &(NetCut){ ROWS, 8, BANDIT_CLOTH, 0.28f, 0.11f, 0 }, hoops);
    }
}

/* A wolf's jaw of iron from the bridge of the nose to under the chin; behind, it goes in under the
 * hood. */
static void add_mask(BanditFigure *f) {
    enum { ROWS = 18, COLS = 28 };
    const BodyAxes *head = &f->pose.axes[TURNS_WITH_HEAD];
    Vec3 points[ROWS * COLS];
    for (int32_t row = 0; row < ROWS; row++) {
        const float t = (float)row / (ROWS - 1);
        for (int32_t col = 0; col < COLS; col++) {
            const float round_ = TAU_F * (float)col / COLS, front = sinf(round_);
            const float beside = fabsf(cosf(round_));
            /* its upper edge rises over the nose and to the ears */
            const float top_m = -0.022f + 0.022f * shape_bell(beside, 0.22f) +
                                0.026f * shape_smooth(0.55f, 1, beside);
            const float up_m = lerpf(top_m, -0.134f, t);
            const float wide = sqrtf(fmaxf(1 - (up_m / 0.142f) * (up_m / 0.142f), 0.02f));
            const float right_m = 0.086f * cosf(round_) * wide * (1 - 0.10f * t);
            float ahead_m = (front > 0 ? 0.100f : 0.070f) * front * powf(wide, 0.8f);
            if (front > 0) { /* the snout, the ridge along it, and the jaw below the mouth */
                const float off_m = fabsf(right_m);
                ahead_m +=
                    0.026f * shape_bell(up_m + 0.040f, 0.028f) * shape_bell(off_m, 0.026f) +
                    0.006f * shape_bell(off_m, 0.006f) * shape_smooth(-0.060f, -0.045f, up_m) -
                    0.012f * shape_bell(up_m + 0.072f, 0.007f) * shape_bell(off_m, 0.040f) +
                    0.012f * shape_bell(up_m + 0.095f, 0.016f) * shape_bell(off_m, 0.026f);
            }
            points[col + row * COLS] =
                vec3_add(f->pose.joint[JOINT_HEAD],
                         body_axes_vector(head, (Vec3){ ahead_m, -right_m, up_m }));
        }
    }
    bandit_net(f, &(NetCut){ ROWS, COLS, BANDIT_MASK, 0.14f, 0.54f, 0 }, points);
}

/* half its size to the side, ahead and up, turned with the head */
static void add_egg(BanditFigure *f, Vec3 at, Vec3 half_m, BanditStuff stuff) {
    enum { ROWS = 11 };
    const BodyAxes *head = &f->pose.axes[TURNS_WITH_HEAD];
    const Vec3 middle = on_head(f, at);
    Hoop hoops[ROWS];
    for (int32_t i = 0; i < ROWS; i++) {
        const float turn = PI_F * (0.004f + 0.992f * (float)i / (ROWS - 1)), wide = sinf(turn);
        hoops[i] = (Hoop){ vec3_add(middle, vec3_scale(head->up, half_m.z * cosf(turn))),
                           vec3_scale(head->left, -1),
                           { half_m.x * wide, half_m.y * wide } };
    }
    bandit_pipe(f, &(NetCut){ ROWS, 16, stuff, PI_F * half_m.z, TAU_F * half_m.x, 0 }, hoops);
}

/* Round the upper bone each limb is turned from how it rests by the shortest way, and round the
 * lower one from there: no twist that jumps. For an arm the rest is ahead, out and up, as the
 * opposite of that, behind the back and down, is where no upper arm goes. */
static Limb limb_of(const Vec3 joint[3], Vec3 rest, Vec3 side) {
    Limb limb = { { joint[0], joint[1], joint[2] }, { side, side } };
    const Vec3 upper = vec3_norm(vec3_sub(joint[1], joint[0]));
    const Vec3 lower = vec3_norm(vec3_sub(joint[2], joint[1]));
    limb.side[0] = bandit_turned(side, rest, upper);
    limb.side[1] = bandit_turned(limb.side[0], upper, lower);
    return limb;
}

static Limb arm_of(const BanditFigure *f, int32_t side) {
    const Vec3 *j = f->pose.joint;
    const BodyAxes *chest = &f->pose.axes[TURNS_WITH_CHEST];
    const Vec3 joint[3] = { j[JOINT_SHOULDER + side], j[JOINT_ELBOW + side],
                            j[JOINT_WRIST + side] };
    const Vec3 rest =
        vec3_norm(body_axes_vector(chest, (Vec3){ 0.75f, 0.60f * side_sign(side), 0.30f }));
    /* column 0 on the upper side */
    const Vec3 up = vec3_norm(vec3_sub(chest->up, vec3_scale(rest, vec3_dot(chest->up, rest))));
    return limb_of(joint, rest, up);
}

static Limb leg_of(const BanditFigure *f, int32_t side) {
    const Vec3 *j = f->pose.joint;
    const BodyAxes *hips = &f->pose.axes[TURNS_WITH_PELVIS];
    const Vec3 joint[3] = { j[JOINT_HIP + side], j[JOINT_KNEE + side], j[JOINT_ANKLE + side] };
    return limb_of(joint, vec3_scale(hips->up, -1), vec3_scale(hips->left, -1));
}

/* 0 at the hip or shoulder, 1 at the middle joint, 2 at the end; round over the middle one */
static Vec3 limb_at(const Limb *limb, float share) {
    const Vec3 *j = limb->joint;
    const Vec3 on = share < 1 ? vec3_lerp(j[0], j[1], share) : vec3_lerp(j[1], j[2], share - 1);
    const float near = 1 - fabsf(share - 1) / 0.22f;
    if (near <= 0) {
        return on;
    }
    const Vec3 inner = vec3_lerp(vec3_lerp(j[1], j[0], 0.22f), vec3_lerp(j[1], j[2], 0.22f),
                                 0.5f + 0.5f * (share - 1) / 0.22f);
    return vec3_lerp(on, inner, 0.45f * near);
}

static Hoop limb_hoop(const Limb *limb, float share, Vec2 half_m) {
    const Vec3 side = vec3_lerp(limb->side[0], limb->side[1], shape_smooth(0.8f, 1.2f, share));
    return (Hoop){ limb_at(limb, share), side, half_m };
}

static void add_limb(BanditFigure *f, const Limb *limb, const NetCut *cut, const float (*table)[2],
                     float times) {
    Hoop hoops[HOOPS_MAX];
    for (int32_t i = 0; i < cut->rows; i++) {
        const float half_m = table[i][1] * times * f->size;
        hoops[i] = limb_hoop(limb, table[i][0], (Vec2){ half_m, half_m });
    }
    bandit_pipe(f, cut, hoops);
}

/* how far the ends in that direction round him are off, between the nearest two that are known */
static Vec3 swung(const BanditFigure *f, Swing which, float ahead, float left) {
    const float turn = atan2f(left, ahead) / TAU_F * SWING_WAYS + SWING_WAYS;
    const int32_t i = (int32_t)turn;
    const float between = turn - (float)i;
    const int32_t a = (int32_t)which + i % SWING_WAYS, b = (int32_t)which + (i + 1) % SWING_WAYS;
    const Vec3 *was = f->man->swing_prev, *now = f->man->swing;
    return vec3_lerp(vec3_lerp(was[a], was[b], between), vec3_lerp(now[a], now[b], between),
                     f->alpha);
}

/* forward, left and up, in her measures: from the neck, from the pelvis, from the head */
static Vec3 on_chest(const BanditFigure *f, Vec3 at) {
    return vec3_add(f->pose.joint[JOINT_NECK],
                    body_axes_vector(&f->pose.axes[TURNS_WITH_CHEST], vec3_scale(at, f->size)));
}

static Vec3 on_hips(const BanditFigure *f, Vec3 at) {
    return vec3_add(f->pose.joint[JOINT_PELVIS],
                    body_axes_vector(&f->pose.axes[TURNS_WITH_PELVIS], vec3_scale(at, f->size)));
}

static Vec3 on_head(const BanditFigure *f, Vec3 at) {
    return vec3_add(f->pose.joint[JOINT_HEAD],
                    body_axes_vector(&f->pose.axes[TURNS_WITH_HEAD], at));
}
