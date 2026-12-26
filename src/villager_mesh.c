#include "villager_mesh.h"

#include "hero_body.h"
#include "hero_shape.h"
#include "villager_load.h"

#define FIRST_PART 100 /* hers end before that */
#define PARTS_EACH 24
#define ROWS_MAX 12
#define COLS_MAX 16
#define ROUND_BOTH                                                                 \
    0.71f /* of the way between the legs: an oval that has both in it, also aslant \
           */

typedef struct {
    SolidMesh *mesh;
    const Villager *v;
    BodyPose pose;
    Vec3 origin, fwd, left; /* level */
    float size;             /* times hers */
    int32_t part;
} Figure;

typedef struct { /* one ring of a pipe: where, half its size, and the way round it at rest */
    Vec3 middle;
    Vec2 half_m;
    float round_m;
} Hoop;

typedef struct {
    int32_t rows, cols;
    FolkStuff stuff;
    float long_m; /* at rest */
    Vec3 side;    /* column 0 is on this side; the front is a quarter further */
    float from;   /* MeshVertex.place.y begins here */
} Pipe;

static void add_pipe(Figure *f, const Pipe *pipe, const Hoop *hoops);
static void add_egg(Figure *f, Vec3 middle, Vec3 half_m, FolkStuff stuff);
static void add_rod(Figure *f, Vec3 from, Vec3 to, Vec2 radius_m, FolkStuff stuff);
static void add_trunk(Figure *f, FolkStuff stuff);
static void add_collar(Figure *f, FolkStuff stuff);
static void add_skirt(Figure *f, float share, FolkStuff stuff);
static void hang_straight(const Figure *f, Hoop *hoops, int32_t rows);
static Vec3 leg_at(const BodyPose *pose, int32_t side, float share);
static void add_arm(Figure *f, int32_t side, FolkStuff stuff);
static void add_leg(Figure *f, int32_t side, float from);
static void add_head(Figure *f);
static void add_hat(Figure *f);
static void add_pack(Figure *f);
static void add_pole(Figure *f, float alpha);
static void add_broom(Figure *f, float alpha);
static void add_hanging(Figure *f, Vec3 end, Vec3 knot);
static Vec3 on_chest(const Figure *f, Vec3 at);
static Vec3 from_head(const Figure *f, Vec3 at);
static float oval_round_m(Vec2 half_m);

void villager_mesh_add(SolidMesh *mesh, const Villager *v, Vec3 origin, float alpha) {
    static const FolkStuff ROBE[VILLAGER_KINDS] = { FOLK_ASH, FOLK_OCHRE, FOLK_HEMP };
    static const float HEM[VILLAGER_KINDS] = { 0.80f, 0.90f, 0.36f }; /* shares of the leg */
    Figure f = {
        .mesh = mesh, .v = v, .pose = body_pose_at(&v->gait.body, alpha), .origin = origin
    };
    f.fwd = (Vec3){ cosf(v->heading_rad), sinf(v->heading_rad), 0 };
    f.left = (Vec3){ -f.fwd.y, f.fwd.x, 0 };
    f.size = v->build.hip_m / HIP_HEIGHT_M;
    /* ponytail: numbers of parts are used again after some people; two of them who then overlap in
     * the picture lack the dark line between them. Give a part 16 bits if that is ever seen. */
    f.part = (int32_t)((v->id * PARTS_EACH) % (UINT8_MAX + 1 - FIRST_PART - PARTS_EACH));
    const FolkStuff robe = ROBE[v->kind];
    add_trunk(&f, robe);
    add_collar(&f, v->kind == VILLAGER_FARMER ? FOLK_SCARF : FOLK_LINEN);
    add_skirt(&f, HEM[v->kind], robe);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        add_arm(&f, side, robe);
        /* no thigh under a long robe: it would come through where he bends */
        add_leg(&f, side, v->kind == VILLAGER_FARMER ? 0.15f : HEM[v->kind] - 0.05f);
    }
    add_head(&f);
    if (v->kind == VILLAGER_FARMER) {
        add_hat(&f);
    }
    if (v->tool == TOOL_STICK || v->tool == TOOL_TAPER) {
        const Vec3 grip = vec3_lerp(v->load.prev_grip, v->load.grip, alpha);
        add_rod(&f, grip, vec3_lerp(v->load.prev_foot, v->load.foot, alpha),
                v->tool == TOOL_TAPER ? (Vec2){ 0.010f, 0.014f } : (Vec2){ 0.019f, 0.014f },
                FOLK_WOOD);
    } else if (v->tool == TOOL_PACK) {
        add_pack(&f);
    } else if (v->tool == TOOL_POLE) {
        add_pole(&f, alpha);
    } else if (v->tool == TOOL_BROOM) {
        add_broom(&f, alpha);
    }
}

/* `weave` is made of the measures at rest, so that no letter changes its place in the cloth when
 * the body moves. */
static void add_pipe(Figure *f, const Pipe *pipe, const Hoop *hoops) {
    MeshRing rings[ROWS_MAX];
    Vec3 points[ROWS_MAX * COLS_MAX];
    for (int32_t i = 0; i < pipe->rows; i++) {
        const Vec3 along =
            vec3_sub(hoops[i < pipe->rows - 1 ? i + 1 : i].middle, hoops[i > 0 ? i - 1 : i].middle);
        rings[i] =
            shape_ring(vec3_sub(hoops[i].middle, f->origin), along, pipe->side, hoops[i].half_m);
    }
    mesh_net_round(rings, pipe->rows, pipe->cols, points);
    const int32_t first = f->mesh->vertex_count;
    mesh_add_net(f->mesh, &(MeshNet){ .points = points,
                                      .cols = pipe->cols,
                                      .rows = pipe->rows,
                                      .closed = true,
                                      .stuff = (uint8_t)pipe->stuff });
    for (int32_t i = first; i < f->mesh->vertex_count; i++) {
        MeshVertex *vertex = &f->mesh->vertices[i];
        const Hoop *hoop = &hoops[(i - first) / (pipe->cols + 1)];
        vertex->weave = (Vec3){ vertex->place.x, vertex->place.y * pipe->long_m, hoop->round_m };
        vertex->place.y += pipe->from;
        vertex->part = (uint8_t)(FIRST_PART + f->part);
    }
    f->part++;
}

/* half its size to the side, ahead and up, turned with the head */
static void add_egg(Figure *f, Vec3 middle, Vec3 half_m, FolkStuff stuff) {
    const BodyAxes *head = &f->pose.axes[TURNS_WITH_HEAD];
    Hoop hoops[9];
    for (int32_t i = 0; i < 9; i++) {
        const float turn = PI_F * (0.004f + 0.992f * (float)i / 8), wide = sinf(turn);
        hoops[i] = (Hoop){ vec3_add(middle, vec3_scale(head->up, half_m.z * cosf(turn))),
                           { half_m.x * wide, half_m.y * wide },
                           TAU_F * half_m.x };
    }
    add_pipe(f, &(Pipe){ 9, 12, stuff, PI_F * half_m.z, vec3_scale(head->left, -1), 0 }, hoops);
}

static void add_rod(Figure *f, Vec3 from, Vec3 to, Vec2 radius_m, FolkStuff stuff) {
    const Hoop hoops[2] = { { from, { radius_m.x, radius_m.x }, TAU_F * radius_m.x },
                            { to, { radius_m.y, radius_m.y }, TAU_F * radius_m.x } };
    /* any side that is not along the rod */
    const Vec3 way = vec3_sub(to, from);
    const Vec3 side = fabsf(way.z) > 0.7f * vec3_len(way) ? f->left : (Vec3){ 0, 0, 1 };
    add_pipe(f, &(Pipe){ 2, 6, stuff, 1.0f, side, 0 }, hoops);
}

/* from the neck down to the belt, and the belt */
static void add_trunk(Figure *f, FolkStuff stuff) {
    /* metres up from the waist, half the width and the depth, forward */
    static const float SHAPE[][4] = {
        { 0.300f, 0.050f, 0.052f, 0.012f },  { 0.268f, 0.085f, 0.066f, 0.006f },
        { 0.235f, 0.158f, 0.084f, 0.000f },  { 0.150f, 0.172f, 0.108f, 0.004f },
        { 0.050f, 0.158f, 0.110f, 0.010f },  { -0.040f, 0.148f, 0.108f, 0.010f },
        { -0.110f, 0.158f, 0.114f, 0.006f },
    };
    const float wide = f->v->build.half_shoulders_m / HALF_SHOULDERS_M;
    const Vec3 waist = f->pose.joint[JOINT_WAIST], pelvis = f->pose.joint[JOINT_PELVIS];
    const BodyAxes *chest = &f->pose.axes[TURNS_WITH_CHEST];
    Hoop hoops[SHAPE_COUNT(SHAPE)];
    for (int32_t i = 0; i < SHAPE_COUNT(SHAPE); i++) {
        const float *row = SHAPE[i], up_m = row[0] * f->size;
        const Vec2 half_m = { row[1] * (i > 0 && i < 4 ? wide : f->size), row[2] * f->size };
        const Vec3 below = vec3_scale(vec3_norm(vec3_sub(waist, pelvis)), up_m);
        const Vec3 on = vec3_add(waist, up_m > 0 ? vec3_scale(chest->up, up_m) : below);
        hoops[i] = (Hoop){ vec3_add(on, vec3_scale(chest->fwd, row[3])), half_m,
                           oval_round_m((Vec2){ 0.16f, 0.11f }) };
    }
    const Vec3 side = vec3_scale(chest->left, -1);
    add_pipe(f, &(Pipe){ SHAPE_COUNT(SHAPE), COLS_MAX, stuff, 0.44f, side, 0 }, hoops);
    Hoop belt[4];
    const BodyAxes *hips = &f->pose.axes[TURNS_WITH_PELVIS];
    for (int32_t i = 0; i < 4; i++) {
        const float bulge_m = i == 0 || i == 3 ? 0.002f : 0.014f;
        const float up_m = (0.175f - 0.024f * (float)i) * f->size;
        belt[i] = (Hoop){ vec3_add(pelvis, vec3_scale(hips->up, up_m)),
                          { hoops[6].half_m.x + bulge_m, hoops[6].half_m.y + bulge_m },
                          hoops[0].round_m };
    }
    add_pipe(f, &(Pipe){ 4, COLS_MAX, FOLK_BELT, 0.08f, side, 0 }, belt);
}

/* two bands from the nape round the neck, crossed on the chest: his left over his right */
static void add_collar(Figure *f, FolkStuff stuff) {
    static const float BAND[][3] = { /* forward, out and up from the neck */
                                     { -0.062f, 0.020f, 0.022f },
                                     { 0.000f, 0.068f, 0.020f },
                                     { 0.084f, 0.042f, -0.040f },
                                     { 0.106f, -0.010f, -0.130f },
                                     { 0.122f, -0.070f, -0.225f }
    };
    const Vec3 side = vec3_scale(f->pose.axes[TURNS_WITH_CHEST].left, -1);
    for (int32_t i = 0; i < SIDE_COUNT; i++) {
        const float over_m = i == SIDE_LEFT ? 0.008f : 0;
        Hoop hoops[SHAPE_COUNT(BAND)];
        for (int32_t k = 0; k < SHAPE_COUNT(BAND); k++) {
            const Vec3 at = { BAND[k][0] + over_m, BAND[k][1] * side_sign(i), BAND[k][2] };
            hoops[k] = (Hoop){ on_chest(f, at), { 0.021f, 0.010f }, 0.06f };
        }
        add_pipe(f, &(Pipe){ SHAPE_COUNT(BAND), 6, stuff, 0.36f, side, 0 }, hoops);
    }
}

/* The robe below the belt goes round both legs, down to `share` of them.
 * ponytail: it follows the legs at once. Cloth that hangs and swings as her hakama does costs 9 us
 * a step for each of them; hero_drape can do it when they are looked at from near. */
static void add_skirt(Figure *f, float share, FolkStuff stuff) {
    enum { ROWS = 11, HIP_ROWS = 3 };
    const float size = f->size, wide = f->v->build.half_hips_m / HALF_HIPS_M;
    const BodyAxes *hips = &f->pose.axes[TURNS_WITH_PELVIS];
    const Vec3 pelvis = f->pose.joint[JOINT_PELVIS];
    const float round_m = oval_round_m((Vec2){ 0.16f, 0.12f });
    Hoop hoops[ROWS];
    /* it hangs from the hips and turns with them: under the belt, and over the seat */
    static const float SEAT[HIP_ROWS][4] = { { 0.150f, 0.150f, 0.106f, 0.004f },
                                             { 0.070f, 0.166f, 0.122f, -0.004f },
                                             { -0.020f, 0.172f, 0.132f, -0.012f } };
    for (int32_t i = 0; i < HIP_ROWS; i++) {
        const Vec3 at = { SEAT[i][3] * size, 0, SEAT[i][0] * size };
        hoops[i] = (Hoop){ vec3_add(pelvis, body_axes_vector(hips, at)),
                           { SEAT[i][1] * size * wide, SEAT[i][2] * size },
                           round_m };
    }
    for (int32_t i = HIP_ROWS; i < ROWS; i++) {
        const float t = (float)(i - HIP_ROWS + 1) / (ROWS - HIP_ROWS), at = lerpf(0.10f, share, t);
        const Vec3 a = leg_at(&f->pose, SIDE_LEFT, at), b = leg_at(&f->pose, SIDE_RIGHT, at);
        const Vec3 apart = vec3_sub(a, b);
        const float cloth_m = lerpf(0.088f, 0.088f - 0.022f * share, t) * size;
        const float seat = shape_smooth(0.40f, 0.05f, at);
        hoops[i] = (Hoop){ vec3_lerp(a, b, 0.5f),
                           { ROUND_BOTH * fabsf(vec3_dot(apart, f->left)) + cloth_m,
                             ROUND_BOTH * fabsf(vec3_dot(apart, f->fwd)) +
                                 cloth_m * (1.05f + 0.35f * seat) },
                           round_m };
    }
    hang_straight(f, hoops + HIP_ROWS - 1, ROWS - HIP_ROWS + 1);
    const float long_m = 0.15f * size + share * (f->v->build.thigh_m + f->v->build.shank_m);
    add_pipe(f, &(Pipe){ ROWS, COLS_MAX, stuff, long_m, vec3_scale(f->left, -1), 1 }, hoops);
}

/* Cloth does not follow the hollow of a knee: before and behind, it hangs at least as far out as
 * the straight line from the first ring to the last. */
static void hang_straight(const Figure *f, Hoop *hoops, int32_t rows) {
    const Hoop top = hoops[0], hem = hoops[rows - 1];
    const float top_m = vec3_dot(top.middle, f->fwd), hem_m = vec3_dot(hem.middle, f->fwd);
    for (int32_t i = 1; i < rows - 1; i++) {
        Hoop *hoop = &hoops[i];
        const float t = (float)i / (float)(rows - 1), at_m = vec3_dot(hoop->middle, f->fwd);
        const float front_m =
            fmaxf(at_m + hoop->half_m.y, lerpf(top_m + top.half_m.y, hem_m + hem.half_m.y, t));
        const float back_m =
            fminf(at_m - hoop->half_m.y, lerpf(top_m - top.half_m.y, hem_m - hem.half_m.y, t));
        hoop->middle = vec3_add(hoop->middle, vec3_scale(f->fwd, 0.5f * (front_m + back_m) - at_m));
        hoop->half_m.y = 0.5f * (front_m - back_m);
    }
}

static Vec3 leg_at(const BodyPose *pose, int32_t side, float share) {
    const Vec3 knee = pose->joint[joint_of(JOINT_KNEE, side)];
    return share < 0.5f ? vec3_lerp(pose->joint[joint_of(JOINT_HIP, side)], knee, 2 * share)
                        : vec3_lerp(knee, pose->joint[joint_of(JOINT_ANKLE, side)], 2 * share - 1);
}

/* the sleeve: narrow for work; then the forearm and the hand */
static void add_arm(Figure *f, int32_t side, FolkStuff stuff) {
    const Vec3 shoulder = f->pose.joint[joint_of(JOINT_SHOULDER, side)];
    const Vec3 elbow = f->pose.joint[joint_of(JOINT_ELBOW, side)];
    const Vec3 wrist = f->pose.joint[joint_of(JOINT_WRIST, side)];
    const Vec3 fingers = f->pose.joint[joint_of(JOINT_HAND, side)];
    const Vec3 hang = { 0, 0, -0.022f * f->size };
    const float s = f->size;
    const Vec3 inner = vec3_lerp(shoulder, f->pose.joint[JOINT_NECK], 0.28f);
    const Vec3 end = vec3_lerp(elbow, wrist, f->v->kind == VILLAGER_FARMER ? 0.25f : 0.62f);
    const Hoop sleeve[5] = {
        { vec3_add(inner, hang), { 0.052f * s, 0.052f * s }, 0.40f },
        { vec3_lerp(shoulder, elbow, 0.08f), { 0.066f * s, 0.070f * s }, 0.40f },
        { vec3_lerp(shoulder, elbow, 0.55f), { 0.058f * s, 0.064f * s }, 0.40f },
        { vec3_add(elbow, vec3_scale(hang, 0.4f)), { 0.056f * s, 0.066f * s }, 0.40f },
        { vec3_add(end, vec3_scale(hang, 0.3f)), { 0.056f * s, 0.074f * s }, 0.40f },
    };
    const Vec3 out = vec3_scale(f->pose.axes[TURNS_WITH_CHEST].left, -1);
    add_pipe(f, &(Pipe){ 5, 10, stuff, 0.42f, out, 2 }, sleeve);
    /* closed round a stick or a strap it is a fist */
    const VillagerTool tool = f->v->tool;
    const float busy = fmaxf(f->v->bow.depth, f->v->stoop);
    const float holds = tool == TOOL_BROOM ? f->v->stoop : 0;
    const float grip = tool == TOOL_PACK    ? 1 - busy
                       : tool == TOOL_NONE  ? 0
                       : side == SIDE_RIGHT ? 1
                                            : holds;
    const float far = lerpf(0.88f, 0.50f, grip), thick = lerpf(1, 1.5f, grip);
    const Hoop hand[7] = {
        { vec3_lerp(elbow, wrist, 0.15f), { 0.036f * s, 0.036f * s }, 0.20f },
        { wrist, { 0.026f * s, 0.024f * s }, 0.20f },
        { vec3_lerp(wrist, fingers, 0.25f * far), { 0.035f * s, 0.022f * s * thick }, 0.20f },
        { vec3_lerp(wrist, fingers, 0.55f * far), { 0.037f * s, 0.021f * s * thick }, 0.20f },
        { vec3_lerp(wrist, fingers, 0.85f * far), { 0.033f * s, 0.016f * s * thick }, 0.20f },
        { vec3_lerp(wrist, fingers, 0.97f * far), { 0.021f * s, 0.010f * s * thick }, 0.20f },
        { vec3_lerp(wrist, fingers, far), { 0.003f, 0.003f }, 0.20f },
    };
    add_pipe(f, &(Pipe){ 7, 8, FOLK_SKIN, 0.30f, out, 0 }, hand);
}

/* what the robe leaves to be seen, from that share of the leg on */
static void add_leg(Figure *f, int32_t side, float from) {
    const BodyPose *pose = &f->pose;
    const Vec3 ankle = pose->joint[joint_of(JOINT_ANKLE, side)];
    const Vec3 ball = pose->joint[joint_of(JOINT_BALL, side)];
    const Vec3 toe = pose->joint[joint_of(JOINT_TOE, side)];
    const float s = f->size;
    static const float LEG[][2] = { { 0.04f, 0.074f }, { 0.25f, 0.070f }, { 0.50f, 0.052f },
                                    { 0.66f, 0.053f }, { 0.85f, 0.037f }, { 1.00f, 0.031f } };
    const FolkStuff stuff = f->v->kind == VILLAGER_FARMER ? FOLK_LEGGINGS : FOLK_SKIN;
    Hoop hoops[SHAPE_COUNT(LEG)];
    for (int32_t i = 0; i < SHAPE_COUNT(LEG); i++) {
        hoops[i] = (Hoop){ leg_at(pose, side, fmaxf(LEG[i][0], from + 0.02f * (float)i)),
                           { LEG[i][1] * s, LEG[i][1] * s * 1.06f },
                           0.34f };
    }
    add_pipe(f, &(Pipe){ SHAPE_COUNT(LEG), 10, stuff, 0.80f, vec3_scale(f->left, -1), 0 }, hoops);
    /* straw sandals: from the heel over the instep to the toes */
    const Vec3 ahead = vec3_norm(vec3_sub(toe, ball)), lift = { 0, 0, 0.022f * s };
    const Vec3 under = vec3_add(ankle, (Vec3){ 0, 0, -0.030f * s });
    const Hoop foot[6] = {
        { vec3_sub(under, vec3_scale(ahead, 0.060f * s)), { 0.004f, 0.004f }, 0.22f },
        { vec3_sub(under, vec3_scale(ahead, 0.045f * s)), { 0.027f * s, 0.027f * s }, 0.22f },
        { vec3_lerp(under, vec3_add(ball, lift), 0.35f), { 0.033f * s, 0.034f * s }, 0.22f },
        { vec3_add(ball, lift), { 0.041f * s, 0.021f * s }, 0.22f },
        { vec3_lerp(ball, vec3_add(toe, lift), 0.8f), { 0.033f * s, 0.014f * s }, 0.22f },
        { vec3_add(toe, vec3_scale(lift, 0.6f)), { 0.004f, 0.004f }, 0.22f },
    };
    add_pipe(f, &(Pipe){ 6, 8, FOLK_FOOT, 0.26f, vec3_scale(f->left, -1), 0 }, foot);
}

/* No mask: a bare face, painted. What is on the head says from above who it is. */
static void add_head(Figure *f) {
    const Vec3 neck = f->pose.joint[JOINT_NECK];
    add_rod(f, from_head(f, (Vec3){ -0.01f, 0, -0.05f }), vec3_add(neck, (Vec3){ 0, 0, -0.03f }),
            (Vec2){ 0.046f, 0.052f }, FOLK_SKIN);
    add_egg(f, from_head(f, (Vec3){ 0, 0, 0 }), (Vec3){ 0.076f, 0.094f, 0.114f }, FOLK_FACE);
    add_egg(f, from_head(f, (Vec3){ 0.094f, 0, -0.012f }), (Vec3){ 0.013f, 0.013f, 0.024f },
            FOLK_SKIN);
    if (f->v->kind == VILLAGER_WOMAN) { /* a cloth tied over the hair, its knot behind */
        add_egg(f, from_head(f, (Vec3){ -0.016f, 0, 0.036f }), (Vec3){ 0.090f, 0.094f, 0.098f },
                FOLK_SCARF);
        add_egg(f, from_head(f, (Vec3){ -0.122f, 0, -0.040f }), (Vec3){ 0.046f, 0.026f, 0.024f },
                FOLK_SCARF);
        return;
    }
    const bool is_old = f->v->kind == VILLAGER_ELDER;
    const FolkStuff hair = is_old ? FOLK_WHITE_HAIR : FOLK_HAIR;
    add_egg(f, from_head(f, (Vec3){ -0.028f, 0, 0.014f }), (Vec3){ 0.084f, 0.086f, 0.106f }, hair);
    if (is_old) { /* the knot of his hair, and his beard */
        add_egg(f, from_head(f, (Vec3){ -0.050f, 0, 0.128f }), (Vec3){ 0.022f, 0.042f, 0.022f },
                hair);
        const Hoop beard[4] = {
            { from_head(f, (Vec3){ 0.062f, 0, -0.066f }), { 0.040f, 0.026f }, 0.20f },
            { from_head(f, (Vec3){ 0.068f, 0, -0.105f }), { 0.038f, 0.028f }, 0.20f },
            { from_head(f, (Vec3){ 0.070f, 0, -0.150f }), { 0.024f, 0.018f }, 0.20f },
            { from_head(f, (Vec3){ 0.070f, 0, -0.195f }), { 0.005f, 0.005f }, 0.20f },
        };
        const Vec3 side = vec3_scale(f->pose.axes[TURNS_WITH_HEAD].left, -1);
        add_pipe(f, &(Pipe){ 4, 8, hair, 0.14f, side, 0 }, beard);
    }
}

/* a cone of straw, wide enough to keep the rain off his shoulders */
static void add_hat(Figure *f) {
    static const float CONE[][2] = { { 0.205f, 0.008f }, { 0.190f, 0.045f }, { 0.130f, 0.150f },
                                     { 0.066f, 0.245f }, { 0.052f, 0.250f }, { 0.070f, 0.140f } };
    Hoop hoops[SHAPE_COUNT(CONE)];
    for (int32_t i = 0; i < SHAPE_COUNT(CONE); i++) {
        hoops[i] = (Hoop){ from_head(f, (Vec3){ -0.010f, 0, CONE[i][0] }),
                           { CONE[i][1], CONE[i][1] },
                           TAU_F * fmaxf(CONE[i][1], 0.04f) };
    }
    const Vec3 side = vec3_scale(f->pose.axes[TURNS_WITH_HEAD].left, -1);
    add_pipe(f, &(Pipe){ SHAPE_COUNT(CONE), COLS_MAX, FOLK_STRAW, 0.46f, side, 0 }, hoops);
}

/* the basket on her back, full of leaves, and its two straps */
static void add_pack(Figure *f) {
    const Vec3 side = vec3_scale(f->pose.axes[TURNS_WITH_CHEST].left, -1);
    static const float WICKER[][2] = { /* metres up from the neck, radius */
                                       { 0.045f, 0.182f },
                                       { 0.030f, 0.192f },
                                       { -0.15f, 0.176f },
                                       { -0.36f, 0.142f },
                                       { -0.38f, 0.060f }
    };
    static const float HEAP[][2] = {
        { 0.150f, 0.003f }, { 0.125f, 0.095f }, { 0.080f, 0.150f }, { 0.030f, 0.172f }
    };
    Hoop hoops[5];
    for (int32_t i = 0; i < 5; i++) {
        hoops[i] = (Hoop){ on_chest(f, (Vec3){ -0.285f, 0, WICKER[i][0] }),
                           { WICKER[i][1], 0.86f * WICKER[i][1] },
                           1.06f };
    }
    add_pipe(f, &(Pipe){ 5, COLS_MAX, FOLK_WICKER, 0.50f, side, 0 }, hoops);
    for (int32_t i = 0; i < 4; i++) {
        hoops[i] = (Hoop){ on_chest(f, (Vec3){ -0.285f, 0, HEAP[i][0] }),
                           { HEAP[i][1], 0.86f * HEAP[i][1] },
                           0.80f };
    }
    add_pipe(f, &(Pipe){ 4, 12, FOLK_LEAVES, 0.24f, side, 0 }, hoops);
    for (int32_t i = 0; i < SIDE_COUNT; i++) {
        const float out = 0.105f * side_sign(i);
        const Hoop strap[4] = {
            { on_chest(f, (Vec3){ -0.120f, out, 0.000f }), { 0.018f, 0.010f }, 0.06f },
            { on_chest(f, (Vec3){ -0.020f, out, 0.032f }), { 0.018f, 0.010f }, 0.06f },
            { on_chest(f, (Vec3){ 0.095f, out, -0.050f }), { 0.018f, 0.010f }, 0.06f },
            { on_chest(f, (Vec3){ 0.105f, 1.3f * out, -0.180f }), { 0.018f, 0.010f }, 0.06f },
        };
        add_pipe(f, &(Pipe){ 4, 6, FOLK_WOOD, 0.40f, side, 0 }, strap);
    }
}

/* a stick with a bundle of bamboo twigs */
static void add_broom(Figure *f, float alpha) {
    const VillagerLoad *load = &f->v->load;
    const Vec3 top = vec3_lerp(load->prev_grip, load->grip, alpha);
    const Vec3 low = vec3_lerp(load->prev_foot, load->foot, alpha);
    static const float TWIGS[][2] = { /* share of the stick from below, radius */
                                      { 0.36f, 0.020f }, { 0.31f, 0.034f }, { 0.20f, 0.052f },
                                      { 0.06f, 0.088f }, { 0.00f, 0.105f }, { -0.005f, 0.030f } };
    add_rod(f, top, vec3_lerp(low, top, 0.3f), (Vec2){ 0.015f, 0.015f }, FOLK_WOOD);
    Hoop hoops[SHAPE_COUNT(TWIGS)];
    for (int32_t i = 0; i < SHAPE_COUNT(TWIGS); i++) {
        hoops[i] = (Hoop){ vec3_lerp(low, top, TWIGS[i][0]),
                           { TWIGS[i][1], 0.55f * TWIGS[i][1] },
                           0.40f };
    }
    add_pipe(f, &(Pipe){ SHAPE_COUNT(TWIGS), 10, FOLK_WICKER, 0.50f, f->left, 0 }, hoops);
}

static void add_pole(Figure *f, float alpha) {
    enum { ROWS = 5 };
    const VillagerLoad *load = &f->v->load;
    const Vec3 front = vec3_lerp(load->prev_grip, load->grip, alpha);
    const Vec3 back = vec3_lerp(load->prev_foot, load->foot, alpha);
    Hoop hoops[ROWS];
    for (int32_t i = 0; i < ROWS; i++) {
        const float t = (float)i / (ROWS - 1), off = 2 * t - 1;
        const float thick_m = lerpf(0.024f, 0.015f, fabsf(off));
        hoops[i] = (Hoop){ vec3_lerp(front, back, t), { thick_m, thick_m }, 0.14f };
        hoops[i].middle.z += 0.05f * (1 - off * off); /* it bends under the load */
    }
    add_pipe(f, &(Pipe){ ROWS, 8, FOLK_WOOD, VILLAGER_POLE_M, f->left, 0 }, hoops);
    add_hanging(f, front, vec3_lerp(load->prev_basket[0], load->basket[0], alpha));
    add_hanging(f, back, vec3_lerp(load->prev_basket[1], load->basket[1], alpha));
}

/* a pail of water on two ropes; it hangs in line with them */
static void add_hanging(Figure *f, Vec3 end, Vec3 knot) {
    static const float WICKER[][2] = { /* metres below the knot, radius */
                                       { 0.030f, 0.160f },
                                       { 0.034f, 0.175f },
                                       { 0.150f, 0.166f },
                                       { 0.250f, 0.154f },
                                       { 0.258f, 0.040f }
    };
    static const float HEAP[][2] = { { 0.062f, 0.003f }, { 0.063f, 0.110f }, { 0.066f, 0.158f } };
    const Vec3 down = vec3_norm(vec3_sub(knot, end));
    Hoop hoops[5];
    for (int32_t i = 0; i < 5; i++) {
        hoops[i] = (Hoop){ vec3_add(knot, vec3_scale(down, WICKER[i][0])),
                           { WICKER[i][1], WICKER[i][1] },
                           1.14f };
    }
    add_pipe(f, &(Pipe){ 5, COLS_MAX, FOLK_WOOD, 0.36f, f->left, 0 }, hoops);
    for (int32_t i = 0; i < 3; i++) {
        hoops[i] = (Hoop){ vec3_add(knot, vec3_scale(down, HEAP[i][0])),
                           { HEAP[i][1], HEAP[i][1] },
                           0.80f };
    }
    add_pipe(f, &(Pipe){ 3, 12, FOLK_LEGGINGS, 0.20f, f->left, 0 }, hoops);
    for (int32_t i = 0; i < SIDE_COUNT; i++) {
        const Vec3 rim = vec3_add(vec3_add(knot, vec3_scale(down, 0.04f)),
                                  vec3_scale(f->left, 0.19f * side_sign(i)));
        add_rod(f, end, rim, (Vec2){ 0.010f, 0.010f }, FOLK_WICKER);
    }
}

/* forward, left and up from the neck, in her measures */
static Vec3 on_chest(const Figure *f, Vec3 at) {
    return vec3_add(f->pose.joint[JOINT_NECK],
                    body_axes_vector(&f->pose.axes[TURNS_WITH_CHEST], vec3_scale(at, f->size)));
}

static Vec3 from_head(const Figure *f, Vec3 at) {
    return vec3_add(f->pose.joint[JOINT_HEAD],
                    body_axes_vector(&f->pose.axes[TURNS_WITH_HEAD], at));
}

/* near enough for signs */
static float oval_round_m(Vec2 half_m) {
    return PI_F * (half_m.x + half_m.y);
}
