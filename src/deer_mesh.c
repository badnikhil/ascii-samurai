#include "deer_mesh.h"

#include "hero_shape.h"

#define PIPE_POINTS_MAX 7
#define PIPE_COLS_MAX 18
#define BESIDE 0.02f /* of the way: over so much the direction of a pipe is taken */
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
    Vec3 points[PIPE_POINTS_MAX]; /* in the world, the first ones where `place` is 0 */
    int32_t count;
    Vec3 side;    /* unit, about square to it: its breadth */
    Vec3 upper;   /* roughly the way its upper side looks */
    float long_m; /* at rest */
    const float (*sizes)[3];
    int32_t size_rows;
    float size_m; /* what the sizes are parts of */
    int32_t cols, rows;
    float wider; /* by this part in the middle: a trunk full of air */
    DeerStuff stuff;
} Pipe;
#define SIZES(table) .sizes = (table), .size_rows = SHAPE_COUNT(table)

typedef struct {
    SolidMesh *mesh;
    DeerPose pose;
    Vec3 origin;
    float h, flanks;
    uint8_t part;
    bool is_young; /* its spots are larger */
} Shaping;

static void add_trunk(Shaping *to);
static void add_neck_and_head(Shaping *to, bool is_stag);
static void add_leg(Shaping *to, int32_t hoof);
static void add_ears(Shaping *to);
static void add_antler(Shaping *to, float out);
static void add_pipe(Shaping *to, const Pipe *pipe);

void deer_mesh_add(SolidMesh *mesh, const Deer *deer, Vec3 origin, float alpha) {
    Shaping to = { mesh, deer_pose_at(&deer->gait, alpha), origin,
                   deer->gait.shoulder_m, deer_flanks(&deer->gait), 1, deer->kind == DEER_FAWN };
    const Vec3 *at = to.pose.at;
    add_trunk(&to);
    add_neck_and_head(&to, deer->kind == DEER_STAG);
    add_ears(&to);
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        add_leg(&to, i);
    }
    const Vec3 tail = vec3_sub(at[DEER_TAIL_TIP], at[DEER_TAIL_ROOT]);
    const Vec3 middle = vec3_lerp(at[DEER_TAIL_ROOT], at[DEER_TAIL_TIP], 0.5f);
    add_pipe(&to, &(Pipe){ .points = { at[DEER_TAIL_ROOT], middle, at[DEER_TAIL_TIP] },
                           .count = 3,
                           .side = to.pose.left,
                           .upper = vec3_cross(tail, to.pose.left),
                           .long_m = 0.17f * to.h,
                           SIZES(TAIL),
                           .size_m = to.h,
                           .cols = 8,
                           .rows = 7,
                           .stuff = COAT_TAIL });
    if (deer->kind == DEER_STAG) {
        add_antler(&to, 1);
        add_antler(&to, -1);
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
    add_pipe(to, &(Pipe){ .points = { rump, at[DEER_HIPS], at[DEER_BACK], at[DEER_WITHERS], chest },
                          .count = 5,
                          .side = to->pose.left,
                          .upper = { 0, 0, 1 },
                          .long_m = 1.04f * to->h,
                          SIZES(TRUNK),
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
    add_pipe(to, &(Pipe){ .points = { root, at[DEER_NECK], at[DEER_THROAT], at[DEER_POLL] },
                          .count = 4,
                          .side = vec3_norm(vec3_add(to->pose.left, side)),
                          .upper = vec3_cross(along, to->pose.left),
                          .long_m = 0.62f * to->h,
                          SIZES(NECK),
                          .size_m = to->h * (is_stag ? STAG_NECK : 1),
                          .cols = 14,
                          .rows = 12,
                          .stuff = COAT_NECK });
    const float size_m = to->h > 0.6f ? to->h : 1.18f * to->h; /* the young have large heads */
    const Vec3 back = vec3_sub(at[DEER_POLL], vec3_scale(nose, 0.05f * size_m));
    const Vec3 middle = vec3_lerp(back, at[DEER_NOSE], 0.5f);
    add_pipe(to, &(Pipe){ .points = { back, middle, at[DEER_NOSE] },
                          .count = 3,
                          .side = side,
                          .upper = to->pose.brow,
                          .long_m = 0.35f * size_m,
                          SIZES(HEAD),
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
    add_pipe(to, &pipe);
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
        add_pipe(to, &(Pipe){ .points = { root, vec3_lerp(root, tip, 0.5f), tip },
                              .count = 3,
                              .side = broad,
                              .upper = vec3_scale(nose, -1),
                              .long_m = 0.16f * to->h,
                              SIZES(EAR),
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
                  SIZES(BEAM),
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
    add_pipe(to, &pipe);
    for (int32_t i = 0; i < 3; i++) {
        const Vec3 from = ON_HEAD(TINES[i][0]), tip = ON_HEAD(TINES[i][1]);
        Vec3 middle = vec3_lerp(from, tip, 0.55f);
        middle = vec3_sub(middle, vec3_scale(brow, 0.02f * to->h));
        add_pipe(to, &(Pipe){ .points = { from, middle, tip },
                              .count = 3,
                              .side = side,
                              .upper = brow,
                              .long_m = 0.18f * to->h,
                              SIZES(TINE),
                              .size_m = to->h,
                              .cols = 6,
                              .rows = 6,
                              .stuff = COAT_ANTLER });
    }
#undef ON_HEAD
}

static void add_pipe(Shaping *to, const Pipe *pipe) {
    MeshRing rings[MESH_RINGS_MAX];
    Vec2 half[MESH_RINGS_MAX];
    Vec3 points[MESH_RINGS_MAX * PIPE_COLS_MAX];
    for (int32_t row = 0; row < pipe->rows; row++) {
        const float t = (float)row / (float)(pipe->rows - 1);
        const float before = fmaxf(t - BESIDE, 0), after = fminf(t + BESIDE, 1);
        const Vec3 along = vec3_sub(shape_way(pipe->points, pipe->count, after),
                                    shape_way(pipe->points, pipe->count, before));
        const Vec3 at = vec3_sub(shape_way(pipe->points, pipe->count, t), to->origin);
        float size[2];
        shape_measure(&pipe->sizes[0][0], pipe->size_rows, 3, t, size);
        half[row] = (Vec2){ size[0] * pipe->size_m, size[1] * pipe->size_m };
        const float full = 1 + pipe->wider * sinf(PI_F * t);
        const Vec2 now = { half[row].x * full, half[row].y * (1 + 0.4f * (full - 1)) };
        rings[row] = shape_ring(at, vec3_norm(along), pipe->side, now);
    }
    mesh_net_round(rings, pipe->rows, pipe->cols, points);
    const int32_t first = to->mesh->vertex_count;
    mesh_add_net(to->mesh, &(MeshNet){ .points = points,
                                       .cols = pipe->cols,
                                       .rows = pipe->rows,
                                       .closed = true,
                                       .stuff = (uint8_t)pipe->stuff });
    if (to->mesh->vertex_count == first) {
        return; /* no room */
    }
    const int32_t across = pipe->cols + 1; /* the first column again at the end */
    for (int32_t row = 0; row < pipe->rows; row++) {
        const float t = (float)row / (float)(pipe->rows - 1);
        const float round_m = TAU_F * sqrtf(0.5f * vec2_dot(half[row], half[row]));
        const float up = vec3_dot(rings[row].ahead, pipe->upper) > 0 ? 0.5f : -0.5f;
        for (int32_t col = 0; col < across; col++) {
            MeshVertex *v = &to->mesh->vertices[first + col + row * across];
            const float u = (float)col / (float)pipe->cols;
            v->place = (Vec2){ 0.5f + up * sinf(TAU_F * u), t };
            v->weave = (Vec3){ u, t * pipe->long_m, round_m };
            v->part = to->part;
            v->share = to->is_young ? UINT8_MAX : 0;
        }
    }
    to->part++;
}
