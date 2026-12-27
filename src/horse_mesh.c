#include "horse_mesh.h"

#include "horse_pose.h"

#define VERTICES_MOST 8000
#define INDICES_MOST (6 * VERTICES_MOST)
#define BREATH_WIDER 0.035f /* of the flanks */

/* 0..1 along the pipe; half the breadth and half the depth, of the withers' height. By eye from
 * photographs of Kiso horses: a deep barrel, a strong short neck, a large head, short legs. */
static const float TRUNK[][3] = {
    { 0.00f, 0.020f, 0.040f }, { 0.03f, 0.070f, 0.085f }, { 0.10f, 0.118f, 0.140f },
    { 0.22f, 0.160f, 0.184f }, { 0.38f, 0.158f, 0.186f }, { 0.50f, 0.170f, 0.204f },
    { 0.65f, 0.172f, 0.222f }, { 0.76f, 0.155f, 0.226f }, { 0.87f, 0.130f, 0.198f },
    { 0.95f, 0.098f, 0.145f }, { 1.00f, 0.030f, 0.060f },
};
static const float NECK[][3] = {
    { 0.00f, 0.100f, 0.170f }, { 0.30f, 0.090f, 0.190f }, { 0.60f, 0.066f, 0.142f },
    { 0.85f, 0.054f, 0.106f }, { 1.00f, 0.046f, 0.080f },
};
static const float HEAD[][3] = {
    { 0.00f, 0.020f, 0.030f }, { 0.08f, 0.056f, 0.068f }, { 0.24f, 0.070f, 0.106f },
    { 0.42f, 0.062f, 0.094f }, { 0.60f, 0.045f, 0.072f }, { 0.80f, 0.037f, 0.056f },
    { 0.93f, 0.040f, 0.052f }, { 0.98f, 0.034f, 0.042f }, { 1.00f, 0.016f, 0.020f },
};
/* round at the top, for a leg that reaches out shows it: a shoulder, no cut pipe */
static const float HIND_LEG[][3] = {
    { 0.00f, 0.010f, 0.020f }, { 0.04f, 0.056f, 0.130f }, { 0.10f, 0.080f, 0.178f },
    { 0.22f, 0.078f, 0.146f },
    { 0.36f, 0.050f, 0.076f }, { 0.46f, 0.030f, 0.044f }, { 0.52f, 0.034f, 0.054f },
    { 0.60f, 0.022f, 0.032f }, { 0.70f, 0.020f, 0.027f }, { 0.76f, 0.029f, 0.034f },
    { 0.85f, 0.024f, 0.028f }, { 0.91f, 0.030f, 0.038f }, { 0.92f, 0.036f, 0.046f },
    { 1.00f, 0.043f, 0.058f },
};
static const float FORE_LEG[][3] = {
    { 0.00f, 0.010f, 0.016f }, { 0.04f, 0.036f, 0.066f }, { 0.12f, 0.058f, 0.112f },
    { 0.25f, 0.047f, 0.076f },
    { 0.40f, 0.032f, 0.044f }, { 0.50f, 0.034f, 0.041f }, { 0.57f, 0.022f, 0.028f },
    { 0.68f, 0.020f, 0.026f }, { 0.75f, 0.028f, 0.032f }, { 0.85f, 0.023f, 0.026f },
    { 0.91f, 0.030f, 0.037f }, { 0.92f, 0.036f, 0.046f }, { 1.00f, 0.044f, 0.058f },
};
static const float EAR[][3] = {
    { 0.00f, 0.020f, 0.018f }, { 0.35f, 0.033f, 0.017f }, { 0.75f, 0.022f, 0.011f },
    { 1.00f, 0.003f, 0.003f },
};
static const float STRAND[][3] = {
    { 0.00f, 0.018f, 0.020f }, { 0.25f, 0.034f, 0.028f }, { 0.60f, 0.036f, 0.024f },
    { 1.00f, 0.003f, 0.003f },
};
static const float MANE_LOCK[][3] = {
    { 0.00f, 0.044f, 0.016f }, { 0.50f, 0.044f, 0.013f }, { 0.85f, 0.026f, 0.009f },
    { 1.00f, 0.005f, 0.003f },
};
static const float BLANKET[][3] = {
    { 0.00f, 0.170f, 0.217f }, { 0.50f, 0.181f, 0.233f }, { 1.00f, 0.177f, 0.240f },
};
static const float ARCH[][3] = {
    { 0.00f, 0.036f, 0.011f }, { 0.50f, 0.027f, 0.013f }, { 1.00f, 0.036f, 0.011f },
};
static const float SEAT[][3] = {
    { 0.00f, 0.085f, 0.014f }, { 0.50f, 0.105f, 0.014f }, { 1.00f, 0.100f, 0.014f },
};
static const float STRAP[][3] = { { 0.00f, 0.0065f, 0.0065f }, { 1.00f, 0.0065f, 0.0065f } };
static const float STIRRUP[][3] = {
    { 0.00f, 0.022f, 0.010f }, { 0.35f, 0.040f, 0.014f }, { 1.00f, 0.046f, 0.011f },
};

typedef struct {
    PipeSink sink;
    HorsePose pose;
    Vec3 reins; /* where they end */
    float flanks;
} Shaping;

static void shape_all(Shaping *to);
static void add_head(Shaping *to);
static void add_leg(Shaping *to, int32_t hoof);
static void add_ears(Shaping *to);
static void add_tail(Shaping *to);
static void add_mane(Shaping *to);
static void add_saddle(Shaping *to);
static void add_reins(Shaping *to);

#define H HORSE_WITHERS_M

bool horse_form_init(SolidMesh *mesh) {
    if (!mesh_init(mesh, VERTICES_MOST, INDICES_MOST, 1)) {
        return false;
    }
    Shaping to = { .sink = { .mesh = mesh, .step = 1 } }; /* where the points lie does not matter */
    shape_all(&to);
    return mesh->left_out == 0;
}

void horse_pipes(const Horse *horse, Vec3 origin, float alpha, PipeWay out[HORSE_PIPES]) {
    Shaping to = { .sink = { .ways = out, .origin = origin },
                   .pose = horse_pose_at(&horse->gait, alpha),
                   .flanks = horse_flanks(&horse->gait) };
    to.reins = vec3_lerp(horse->reins_prev, horse->reins, alpha);
    shape_all(&to);
}

static void shape_all(Shaping *to) {
    const Vec3 *at = to->pose.at;
    const Vec3 hind = vec3_norm(vec3_sub(at[HORSE_CROUP], at[HORSE_BELLY]));
    const Vec3 rump = vec3_add(at[HORSE_CROUP], vec3_scale(hind, 0.185f * H));
    pipe_add(&to->sink,
             &(Pipe){ .points = { rump, at[HORSE_CROUP], at[HORSE_BELLY], at[HORSE_GIRTH],
                                  at[HORSE_CHEST] },
                      .count = 5,
                      .side = to->pose.trunk.left,
                      .upper = to->pose.trunk.up,
                      .long_m = 1.0f * H,
                      PIPE_SIZES(TRUNK),
                      .size_m = H,
                      .cols = 24,
                      .rows = 25,
                      .wider = BREATH_WIDER * to->flanks,
                      .stuff = HORSE_COAT_TRUNK });
    add_head(to);
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        add_leg(to, i);
    }
    add_ears(to);
    add_tail(to);
    add_mane(to);
    add_saddle(to);
    add_reins(to);
}

/* and the neck */
static void add_head(Shaping *to) {
    const Vec3 *at = to->pose.at;
    const Vec3 nose = vec3_norm(vec3_sub(at[HORSE_NOSE], at[HORSE_POLL]));
    const Vec3 side = vec3_norm(vec3_cross(to->pose.brow, nose));
    const Vec3 along = vec3_sub(at[HORSE_POLL], at[HORSE_NECK]);
    const Vec3 root = horse_on_trunk(&to->pose, (Vec3){ 0.22f, 0, 0.805f });
    pipe_add(&to->sink,
             &(Pipe){ .points = { root, at[HORSE_NECK], at[HORSE_THROAT], at[HORSE_POLL] },
                      .count = 4,
                      .side = vec3_norm(vec3_add(to->pose.trunk.left, side)),
                      .upper = vec3_cross(along, to->pose.trunk.left),
                      .long_m = 0.70f * H,
                      PIPE_SIZES(NECK),
                      .size_m = H,
                      .cols = 18,
                      .rows = 16,
                      .stuff = HORSE_COAT_NECK });
    const Vec3 back = vec3_sub(at[HORSE_POLL], vec3_scale(nose, 0.05f * H));
    /* the line of brow and nose is straight, the jaw hangs under it */
    const Vec3 middle = vec3_sub(vec3_lerp(back, at[HORSE_NOSE], 0.5f), vec3_scale(to->pose.brow, 0.020f * H));
    pipe_add(&to->sink,
             &(Pipe){ .points = { back, middle, at[HORSE_NOSE] },
                      .count = 3,
                      .side = side,
                      .upper = to->pose.brow,
                      .long_m = 0.43f * H,
                      PIPE_SIZES(HEAD),
                      .size_m = H,
                      .cols = 18,
                      .rows = 20,
                      .stuff = HORSE_COAT_HEAD });
}

static void add_leg(Shaping *to, int32_t hoof) {
    const Vec3 *leg = &to->pose.at[horse_leg_joint(hoof, LEG_ROOT)];
    const BodyAxes *trunk = &to->pose.trunk;
    const bool fore = hoof_is_fore(hoof);
    const Vec3 up = body_axes_vector(trunk, (Vec3){ 0.01f, -0.012f * hoof_side(hoof), 0.09f });
    /* a fore leg that reaches far draws its elbow along, but its shoulder stays in the trunk */
    const Vec3 shoulder = { ELBOW_AHEAD + 0.02f, 0.8f * FORE_APART * hoof_side(hoof), ELBOW_UP + 0.16f };
    const Vec3 top = fore ? horse_on_trunk(&to->pose, shoulder)
                          : vec3_add(leg[LEG_ROOT], vec3_scale(up, H));
    Pipe pipe = { .points = { top, leg[LEG_UPPER],
                              leg[LEG_LOWER], leg[LEG_FETLOCK], leg[LEG_HOOF] },
                  .count = 5,
                  .side = trunk->left,
                  .upper = trunk->fwd,
                  .long_m = (fore ? 0.74f : 0.95f) * H,
                  .size_m = H,
                  .cols = 10,
                  .rows = 27,
                  .stuff = HORSE_COAT_LEG };
    pipe.sizes = fore ? FORE_LEG : HIND_LEG;
    pipe.size_rows = (int32_t)(fore ? sizeof FORE_LEG / sizeof FORE_LEG[0]
                                    : sizeof HIND_LEG / sizeof HIND_LEG[0]);
    pipe_add(&to->sink, &pipe);
}

static void add_ears(Shaping *to) {
    const Vec3 *at = to->pose.at;
    const Vec3 nose = vec3_norm(vec3_sub(at[HORSE_NOSE], at[HORSE_POLL]));
    const Vec3 side = vec3_cross(to->pose.brow, nose);
    for (int32_t i = 0; i < 2; i++) {
        const Vec3 tip = at[HORSE_EAR_LEFT + i], way = vec3_sub(tip, at[HORSE_POLL]);
        const Vec3 aside = vec3_scale(side, (i == 0 ? 0.030f : -0.030f) * H);
        const Vec3 root = vec3_add(vec3_lerp(at[HORSE_POLL], tip, 0.25f), aside);
        pipe_add(&to->sink, &(Pipe){ .points = { root, vec3_lerp(root, tip, 0.5f), tip },
                                     .count = 3,
                                     .side = vec3_norm(vec3_cross(way, nose)),
                                     .upper = vec3_scale(nose, -1),
                                     .long_m = 0.12f * H,
                                     PIPE_SIZES(EAR),
                                     .size_m = H,
                                     .cols = 8,
                                     .rows = 7,
                                     .stuff = HORSE_COAT_EAR });
    }
}

/* locks beside each other round the bone, that spread towards their ends, of unequal length */
static void add_tail(Shaping *to) {
    static const Vec2 LIES[HORSE_STRANDS] = { /* aside, behind */
        { -0.9f, 0.1f }, { -0.45f, 0.8f }, { 0, -0.2f }, { 0.45f, 0.7f }, { 0.9f, 0 } };
    static const float LONG[HORSE_STRANDS] = { 0.70f, 0.88f, 1, 0.80f, 0.62f };
    const Vec3 *at = to->pose.at, *trunk[2] = { &to->pose.trunk.left, &to->pose.trunk.fwd };
    for (int32_t i = 0; i < HORSE_STRANDS; i++) {
        Pipe pipe = { .points = { at[HORSE_DOCK] },
                      .count = 1 + HORSE_TAIL_NODES,
                      .side = *trunk[0],
                      .upper = vec3_scale(*trunk[1], -1),
                      .long_m = 0.56f * H,
                      PIPE_SIZES(STRAND),
                      .size_m = H,
                      .cols = 7,
                      .rows = 16,
                      .stuff = HORSE_HAIR };
        for (int32_t k = 0; k < HORSE_TAIL_NODES; k++) {
            const float out_m = lerpf(0.014f, 0.040f, (float)k / (HORSE_TAIL_NODES - 1)) * H;
            const Vec3 bone = vec3_lerp(at[HORSE_DOCK], at[HORSE_TAIL + k], LONG[i]);
            pipe.points[k + 1] = vec3_add(bone, vec3_add(vec3_scale(*trunk[0], LIES[i].x * out_m),
                                                         vec3_scale(*trunk[1], -LIES[i].y * out_m)));
        }
        pipe_add(&to->sink, &pipe);
    }
}

static void add_mane(Shaping *to) {
    const Vec3 *at = to->pose.at;
    const Vec3 line = vec3_norm(vec3_sub(at[HORSE_POLL], at[HORSE_NECK]));
    const Vec3 crest = vec3_cross(line, to->pose.trunk.left);
    for (int32_t i = 0; i < HORSE_LOCKS; i++) {
        const Vec3 root = horse_lock_root(&to->pose, i), tip = at[HORSE_MANE + i];
        /* up over the crest first, then down */
        const Vec3 side = vec3_scale(to->pose.trunk.left, i % 2 ? 0.03f * H : -0.03f * H);
        const Vec3 over = i ? vec3_add(vec3_add(vec3_lerp(root, tip, 0.42f), side), vec3_scale(crest, 0.03f * H))
                            : vec3_lerp(root, tip, 0.5f);
        const Vec3 broad = i ? line : vec3_norm(vec3_cross(to->pose.brow, vec3_sub(tip, root)));
        pipe_add(&to->sink, &(Pipe){ .points = { root, over, tip },
                                     .count = 3,
                                     .side = broad,
                                     .upper = vec3_scale(to->pose.trunk.left, i % 2 ? 1.0f : -1.0f),
                                     .long_m = 0.23f * H,
                                     PIPE_SIZES(MANE_LOCK),
                                     .size_m = H,
                                     .cols = 7,
                                     .rows = 9,
                                     .stuff = HORSE_HAIR });
    }
}

/* An arch of wood before her and one behind her, a leather seat between them, and under it a cloth
 * over its back; a stirrup at each side. */
static void add_saddle(Shaping *to) {
    const HorsePose *pose = &to->pose;
#define ON(a, b, c) horse_on_trunk(pose, (Vec3){ a, b, c })
    pipe_add(&to->sink, &(Pipe){ .points = { ON(-0.15f, 0, 0.752f), ON(0.03f, 0, 0.750f), ON(0.20f, 0, 0.744f) },
                                 .count = 3,
                                 .side = pose->trunk.left,
                                 .upper = pose->trunk.up,
                                 .long_m = 0.35f * H,
                                 PIPE_SIZES(BLANKET),
                                 .size_m = H,
                                 .cols = 26,
                                 .rows = 9,
                                 .wider = 0.4f * BREATH_WIDER * to->flanks,
                                 .stuff = HORSE_BLANKET });
    for (int32_t i = 0; i < 2; i++) {
        const float a = i == 0 ? 0.185f : -0.085f, top = i == 0 ? 1.070f : 1.055f;
        pipe_add(&to->sink,
                 &(Pipe){ .points = { ON(a, 0.155f, 0.895f), ON(a, 0.110f, 1.005f), ON(a, 0, top),
                                      ON(a, -0.110f, 1.005f), ON(a, -0.155f, 0.895f) },
                          .count = 5,
                          .side = pose->trunk.up,
                          .upper = pose->trunk.fwd,
                          .long_m = 0.45f * H,
                          PIPE_SIZES(ARCH),
                          .size_m = H,
                          .cols = 8,
                          .rows = 17,
                          .stuff = HORSE_LACQUER });
    }
    pipe_add(&to->sink, &(Pipe){ .points = { ON(-0.085f, 0, 1.020f), ON(0.05f, 0, 0.992f), ON(0.185f, 0, 1.030f) },
                                 .count = 3,
                                 .side = pose->trunk.left,
                                 .upper = pose->trunk.up,
                                 .long_m = 0.27f * H,
                                 PIPE_SIZES(SEAT),
                                 .size_m = H,
                                 .cols = 10,
                                 .rows = 7,
                                 .stuff = HORSE_LACQUER });
    for (int32_t i = 0; i < 2; i++) {
        const float side = i == 0 ? 1.0f : -1.0f;
        const Vec3 foot = horse_stirrup(pose, i == 0);
        const Vec3 top = vec3_add(foot, vec3_scale(pose->trunk.up, 0.115f * H));
        pipe_add(&to->sink, &(Pipe){ .points = { ON(0.10f, side * 0.150f, 0.95f), ON(0.10f, side * 0.200f, 0.78f), top },
                                     .count = 3,
                                     .side = pose->trunk.fwd,
                                     .upper = pose->trunk.left,
                                     .long_m = 0.35f * H,
                                     PIPE_SIZES(STRAP),
                                     .size_m = 1.6f * H,
                                     .cols = 6,
                                     .rows = 8,
                                     .stuff = HORSE_ROPE });
        /* a Japanese stirrup: no ring but a tray that the whole foot stands in, open behind */
        const Vec3 toe = vec3_add(foot, vec3_scale(pose->trunk.fwd, 0.075f * H));
        const Vec3 heel = vec3_sub(foot, vec3_scale(pose->trunk.fwd, 0.085f * H));
        pipe_add(&to->sink, &(Pipe){ .points = { top, vec3_add(toe, vec3_scale(pose->trunk.up, 0.045f * H)),
                                                 toe, foot, heel },
                                     .count = 5,
                                     .side = pose->trunk.left,
                                     .upper = pose->trunk.fwd,
                                     .long_m = 0.3f * H,
                                     PIPE_SIZES(STIRRUP),
                                     .size_m = H,
                                     .cols = 8,
                                     .rows = 14,
                                     .stuff = HORSE_LACQUER });
    }
#undef ON
}

/* from the corners of its mouth to her hand, or over the saddle; and a breast strap */
static void add_reins(Shaping *to) {
    const HorsePose *pose = &to->pose;
    const Vec3 nose = vec3_norm(vec3_sub(pose->at[HORSE_NOSE], pose->at[HORSE_POLL]));
    const Vec3 side = vec3_cross(pose->brow, nose);
    for (int32_t i = 0; i < 2; i++) {
        const float out = i == 0 ? 1.0f : -1.0f;
        const Vec3 mouth =
            vec3_add(vec3_sub(pose->at[HORSE_NOSE], vec3_scale(nose, 0.085f * H)),
                     vec3_add(vec3_scale(side, out * 0.046f * H), vec3_scale(pose->brow, -0.018f * H)));
        const Vec3 beside = horse_on_trunk(pose, (Vec3){ 0.42f, out * 0.145f, 0.99f });
        Vec3 middle = vec3_lerp(vec3_lerp(mouth, to->reins, 0.5f), beside, 0.45f);
        middle.z -= 0.02f * H; /* it sags a little */
        pipe_add(&to->sink, &(Pipe){ .points = { mouth, middle, to->reins },
                                     .count = 3,
                                     .side = pose->trunk.left,
                                     .upper = pose->trunk.up,
                                     .long_m = 0.8f * H,
                                     PIPE_SIZES(STRAP),
                                     .size_m = H,
                                     .cols = 6,
                                     .rows = 14,
                                     .stuff = HORSE_ROPE });
    }
    pipe_add(&to->sink,
             &(Pipe){ .points = { horse_on_trunk(pose, (Vec3){ 0.20f, 0.178f, 0.80f }),
                                  horse_on_trunk(pose, (Vec3){ 0.40f, 0.125f, 0.74f }),
                                  horse_on_trunk(pose, (Vec3){ 0.485f, 0, 0.72f }),
                                  horse_on_trunk(pose, (Vec3){ 0.40f, -0.125f, 0.74f }),
                                  horse_on_trunk(pose, (Vec3){ 0.20f, -0.178f, 0.80f }) },
                      .count = 5,
                      .side = pose->trunk.up,
                      .upper = pose->trunk.fwd,
                      .long_m = 0.7f * H,
                      PIPE_SIZES(STRAP),
                      .size_m = 1.8f * H,
                      .cols = 6,
                      .rows = 16,
                      .stuff = HORSE_ROPE });
}
