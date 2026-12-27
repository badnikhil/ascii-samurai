#include "deer_mesh.h"

#include "hero_shape.h"

#define VERTICES_MOST 7000 /* of all kinds together */
#define INDICES_MOST (8 * VERTICES_MOST)
#define STAG_NECK 1.22f
#define BREATH_WIDER 0.055f /* of the flanks */

/* key: 0..1 along the pipe; half the breadth and half the depth, of the withers' height */
static const float TRUNK[][3] = {
    { 0.00f, 0.030f, 0.050f }, { 0.03f, 0.085f, 0.105f }, { 0.10f, 0.120f, 0.155f },
    { 0.22f, 0.134f, 0.182f }, { 0.45f, 0.128f, 0.174f }, { 0.62f, 0.132f, 0.208f },
    { 0.76f, 0.120f, 0.228f }, { 0.88f, 0.100f, 0.180f }, { 0.95f, 0.076f, 0.130f },
    { 1.00f, 0.030f, 0.060f },
};
static const float NECK[][3] = {
    { 0.00f, 0.088f, 0.185f }, { 0.30f, 0.076f, 0.135f }, { 0.60f, 0.050f, 0.075f },
    { 0.90f, 0.044f, 0.058f }, { 1.00f, 0.040f, 0.050f },
};
static const float HEAD[][3] = {
    { 0.00f, 0.015f, 0.018f }, { 0.08f, 0.046f, 0.052f }, { 0.28f, 0.058f, 0.066f },
    { 0.45f, 0.052f, 0.060f }, { 0.62f, 0.034f, 0.044f }, { 0.85f, 0.026f, 0.032f },
    { 0.96f, 0.025f, 0.028f }, { 1.00f, 0.010f, 0.012f },
};
static const float HIND_LEG[][3] = {
    { 0.00f, 0.040f, 0.100f }, { 0.12f, 0.056f, 0.128f },  { 0.25f, 0.050f, 0.098f },
    { 0.40f, 0.028f, 0.045f }, { 0.52f, 0.018f, 0.026f },  { 0.60f, 0.024f, 0.041f },
    { 0.68f, 0.0145f, 0.019f }, { 0.86f, 0.0145f, 0.018f },  { 0.91f, 0.021f, 0.024f },
    { 0.96f, 0.018f, 0.020f }, { 0.975f, 0.026f, 0.034f }, { 1.00f, 0.028f, 0.040f },
};
static const float FORE_LEG[][3] = {
    { 0.00f, 0.030f, 0.080f }, { 0.12f, 0.044f, 0.092f },  { 0.28f, 0.034f, 0.056f },
    { 0.42f, 0.023f, 0.032f }, { 0.55f, 0.017f, 0.021f },  { 0.61f, 0.025f, 0.030f },
    { 0.68f, 0.0145f, 0.017f }, { 0.86f, 0.0140f, 0.017f },  { 0.91f, 0.020f, 0.022f },
    { 0.96f, 0.017f, 0.019f }, { 0.975f, 0.025f, 0.032f }, { 1.00f, 0.027f, 0.038f },
};
static const float EAR[][3] = {
    { 0.00f, 0.018f, 0.018f },
    { 0.35f, 0.046f, 0.014f },
    { 0.65f, 0.040f, 0.010f },
    { 1.00f, 0.006f, 0.005f },
};
static const float TAIL[][3] = {
    { 0.00f, 0.030f, 0.022f },
    { 0.35f, 0.044f, 0.024f },
    { 0.75f, 0.034f, 0.018f },
    { 1.00f, 0.008f, 0.006f },
};
static const float BEAM[][3] = {
    { 0.00f, 0.033f, 0.033f },
    { 0.10f, 0.027f, 0.027f },
    { 0.80f, 0.019f, 0.019f },
    { 1.00f, 0.006f, 0.006f },
};
static const float TINE[][3] = {
    { 0.00f, 0.020f, 0.020f },
    { 0.60f, 0.015f, 0.015f },
    { 1.00f, 0.005f, 0.005f },
};

typedef struct {
    PipeSink sink;
    DeerPose pose;
    float h, flanks;
} Shaping;

static void add_trunk(Shaping *to);
static void add_neck_and_head(Shaping *to, bool is_stag);
static void add_leg(Shaping *to, int32_t hoof);
static void add_ears(Shaping *to);
static void add_antler(Shaping *to, float out);
static void shape_all(Shaping *to, DeerKind kind);

/* The indices of the fine net of a kind, then those of the coarse one. */
bool deer_forms_init(DeerForms *forms) {
    SolidMesh *mesh = &forms->mesh;
    if (!mesh_init(mesh, VERTICES_MOST, INDICES_MOST, 1)) {
        return false;
    }
    for (int32_t kind = 0; kind < DEER_KINDS; kind++) {
        const float h = DEER_BUILD[kind].shoulder_m;
        const int32_t vertices = mesh->vertex_count;
        for (int32_t step = 1; step <= 2; step++) {
            const int32_t first = mesh->index_count;
            mesh->vertex_count = vertices;
            Shaping to = { .sink = { .mesh = mesh,
                                     .step = step,
                                     .share = kind == DEER_FAWN ? UINT8_MAX : 0 },
                           .h = h };
            shape_all(&to, (DeerKind)kind);
            *(step == 1 ? &forms->fine[kind] : &forms->coarse[kind]) =
                (DeerNet){ first, mesh->index_count - first };
        }
    }
    return mesh->left_out == 0;
}

void deer_forms_shutdown(DeerForms *forms) {
    mesh_shutdown(&forms->mesh);
}

void deer_pipes(const Deer *deer, int32_t self, Vec3 origin, float alpha,
                DeerPipe out[DEER_PIPES]) {
    Shaping to = { .sink = { .ways = out, .origin = origin, .self = self },
                   .pose = deer_pose_at(&deer->gait, alpha),
                   .h = deer->gait.shoulder_m,
                   .flanks = deer_flanks(&deer->gait) };
    shape_all(&to, deer->kind);
}

static void shape_all(Shaping *to, DeerKind kind) {
    const Vec3 *at = to->pose.at;
    add_trunk(to);
    add_neck_and_head(to, kind == DEER_STAG);
    add_ears(to);
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        add_leg(to, i);
    }
    const Vec3 tail = vec3_sub(at[DEER_TAIL_TIP], at[DEER_TAIL_ROOT]);
    const Vec3 middle = vec3_lerp(at[DEER_TAIL_ROOT], at[DEER_TAIL_TIP], 0.5f);
    pipe_add(&to->sink, &(Pipe){ .points = { at[DEER_TAIL_ROOT], middle, at[DEER_TAIL_TIP] },
                           .count = 3,
                           .side = to->pose.left,
                           .upper = vec3_cross(tail, to->pose.left),
                           .long_m = 0.17f * to->h,
                           PIPE_SIZES(TAIL),
                           .size_m = to->h,
                           .cols = 8,
                           .rows = 7,
                           .stuff = COAT_TAIL });
    if (kind == DEER_STAG) {
        add_antler(to, 1);
        add_antler(to, -1);
    }
}

/* they change it in May and again from September on */
float deer_summer_coat(const SimClock *clock) {
    const float day = (float)clock->day_of_year;
    return clampf((day - 121) / 30, 0, 1) * clampf((290 - day) / 35, 0, 1);
}

static void add_trunk(Shaping *to) {
    const Vec3 *at = to->pose.at;
    const Vec3 hind = vec3_norm(vec3_sub(at[DEER_HIPS], at[DEER_BACK]));
    const Vec3 fore = vec3_norm(vec3_sub(at[DEER_WITHERS], at[DEER_BACK]));
    const Vec3 rump = vec3_add(at[DEER_HIPS], vec3_scale(hind, 0.18f * to->h));
    Vec3 chest = vec3_add(at[DEER_WITHERS], vec3_scale(fore, 0.16f * to->h));
    chest.z -= 0.09f * to->h;
    pipe_add(&to->sink, &(Pipe){ .points = { rump, at[DEER_HIPS], at[DEER_BACK], at[DEER_WITHERS], chest },
                          .count = 5,
                          .side = to->pose.left,
                          .upper = { 0, 0, 1 },
                          .long_m = 1.04f * to->h,
                          PIPE_SIZES(TRUNK),
                          .size_m = to->h,
                          .cols = 18,
                          .rows = 19,
                          .wider = BREATH_WIDER * to->flanks,
                          .stuff = COAT_TRUNK });
}

static void add_neck_and_head(Shaping *to, bool is_stag) {
    const Vec3 *at = to->pose.at;
    const Vec3 nose = vec3_norm(vec3_sub(at[DEER_NOSE], at[DEER_POLL]));
    const Vec3 side = vec3_norm(vec3_cross(to->pose.brow, nose));
    const Vec3 along = vec3_sub(at[DEER_POLL], at[DEER_NECK]);
    const Vec3 root = at[DEER_WITHERS];
    pipe_add(&to->sink, &(Pipe){ .points = { root, at[DEER_NECK], at[DEER_THROAT], at[DEER_POLL] },
                          .count = 4,
                          .side = vec3_norm(vec3_add(to->pose.left, side)),
                          .upper = vec3_cross(along, to->pose.left),
                          .long_m = 0.62f * to->h,
                          PIPE_SIZES(NECK),
                          .size_m = to->h * (is_stag ? STAG_NECK : 1),
                          .cols = 14,
                          .rows = 12,
                          .stuff = COAT_NECK });
    const float size_m = to->h > 0.6f ? to->h : 1.18f * to->h; /* the young have large heads */
    const Vec3 back = vec3_sub(at[DEER_POLL], vec3_scale(nose, 0.05f * size_m));
    const Vec3 middle = vec3_lerp(back, at[DEER_NOSE], 0.5f);
    pipe_add(&to->sink, &(Pipe){ .points = { back, middle, at[DEER_NOSE] },
                          .count = 3,
                          .side = side,
                          .upper = to->pose.brow,
                          .long_m = 0.35f * size_m,
                          PIPE_SIZES(HEAD),
                          .size_m = size_m,
                          .cols = 14,
                          .rows = 14,
                          .stuff = COAT_HEAD });
}

static void add_leg(Shaping *to, int32_t hoof) {
    const Vec3 *leg = &to->pose.at[deer_leg_joint(hoof, LEG_ROOT)];
    const bool fore = hoof_is_fore(hoof);
    const Vec3 root = leg[LEG_ROOT], inwards = vec3_scale(to->pose.left, -hoof_side(hoof));
    Vec3 top = vec3_add(root, vec3_scale(inwards, 0.015f * to->h));
    top.z += (fore ? 0.17f : 0.04f) * to->h;
    Pipe pipe = { .points = { top, leg[LEG_UPPER], leg[LEG_LOWER], leg[LEG_FETLOCK],
                              leg[LEG_HOOF] },
                  .count = 5,
                  .side = to->pose.left,
                  .upper = vec3_cross(to->pose.left, (Vec3){ 0, 0, 1 }),
                  .long_m = (fore ? 0.77f : 0.95f) * to->h,
                  .size_m = to->h,
                  .cols = 8,
                  .rows = 21,
                  .stuff = COAT_LEG };
    pipe.sizes = fore ? FORE_LEG : HIND_LEG;
    pipe.size_rows = SHAPE_COUNT(FORE_LEG);
    pipe_add(&to->sink, &pipe);
}

static void add_ears(Shaping *to) {
    const Vec3 *at = to->pose.at;
    const Vec3 nose = vec3_norm(vec3_sub(at[DEER_NOSE], at[DEER_POLL]));
    const Vec3 side = vec3_cross(to->pose.brow, nose);
    for (int32_t i = 0; i < 2; i++) {
        const Vec3 tip = at[DEER_EAR_LEFT + i], way = vec3_sub(tip, at[DEER_POLL]);
        const Vec3 aside = vec3_scale(side, (i == 0 ? 0.030f : -0.030f) * to->h);
        const Vec3 root = vec3_add(vec3_lerp(at[DEER_POLL], tip, 0.12f), aside);
        /* its hollow looks forward and out */
        const Vec3 broad = vec3_norm(vec3_cross(way, vec3_add(nose, vec3_scale(aside, 9))));
        pipe_add(&to->sink, &(Pipe){ .points = { root, vec3_lerp(root, tip, 0.5f), tip },
                              .count = 3,
                              .side = broad,
                              .upper = vec3_scale(nose, -1),
                              .long_m = 0.16f * to->h,
                              PIPE_SIZES(EAR),
                              .size_m = to->h,
                              .cols = 8,
                              .rows = 7,
                              .stuff = COAT_EAR });
    }
}

/* A grown stag's four points: a brow tine, two on the way and the end. Up, back and out, then the
 * beam comes forward again. In parts of the withers' height: along the nose, to its side, out of
 * the brow. */
static void add_antler(Shaping *to, float out) {
    static const Vec3 WAY[5] = { { 0.03f, 0.028f, 0.05f },
                                 { -0.07f, 0.075f, 0.16f },
                                 { -0.13f, 0.150f, 0.28f },
                                 { -0.11f, 0.200f, 0.40f },
                                 { -0.03f, 0.190f, 0.52f } };
    static const Vec3 TINES[3][2] = { { { -0.02f, 0.050f, 0.10f }, { 0.13f, 0.080f, 0.20f } },
                                      { { -0.12f, 0.130f, 0.25f }, { 0.04f, 0.165f, 0.34f } },
                                      { { -0.12f, 0.190f, 0.36f }, { -0.20f, 0.165f, 0.50f } } };
    const Vec3 *at = to->pose.at;
    const Vec3 nose = vec3_norm(vec3_sub(at[DEER_NOSE], at[DEER_POLL])), brow = to->pose.brow;
    const Vec3 side = vec3_scale(vec3_cross(brow, nose), out);
    Pipe pipe = { .count = 5,
                  .side = side,
                  .upper = brow,
                  .long_m = 0.60f * to->h,
                  PIPE_SIZES(BEAM),
                  .size_m = to->h,
                  .cols = 7,
                  .rows = 13,
                  .stuff = COAT_ANTLER };
#define ON_HEAD(p)                                                                            \
    vec3_add(at[DEER_POLL],                                                                   \
             vec3_scale(vec3_add(vec3_scale(nose, (p).x),                                     \
                                 vec3_add(vec3_scale(side, (p).y), vec3_scale(brow, (p).z))), \
                        to->h))
    for (int32_t i = 0; i < 5; i++) {
        pipe.points[i] = ON_HEAD(WAY[i]);
    }
    pipe_add(&to->sink, &pipe);
    for (int32_t i = 0; i < 3; i++) {
        const Vec3 from = ON_HEAD(TINES[i][0]), tip = ON_HEAD(TINES[i][1]);
        Vec3 middle = vec3_lerp(from, tip, 0.55f);
        middle = vec3_sub(middle, vec3_scale(brow, 0.02f * to->h));
        pipe_add(&to->sink, &(Pipe){ .points = { from, middle, tip },
                              .count = 3,
                              .side = side,
                              .upper = brow,
                              .long_m = 0.18f * to->h,
                              PIPE_SIZES(TINE),
                              .size_m = to->h,
                              .cols = 6,
                              .rows = 6,
                              .stuff = COAT_ANTLER });
    }
#undef ON_HEAD
}
