#include "hero_head.h"

#include "hash.h"
#include "hero_body.h"
#include "hero_mesh.h"
#include "hero_shape.h"

#define FACE_COLS 79 /* closer together before her than behind */
#define FACE_ROWS 50
#define EAR_COLS 20
#define EAR_ROWS 9
#define HAIR_COLS 110
#define HAIR_ROWS 26
#define STRAND_COLS 6
#define STRAND_ROWS 10
#define FRINGE 54
#define WISPS 26 /* loose hairs at the outline */
#define LOOP_COLS 10
#define LOOP_ROWS 9

/* clang-format off */
/* The head without hair, metres from the middle of the skull. Breadth 143 mm, length 181 mm, height
 * from the chin 222 mm: chosen by eye for 1.65 m, seven and a half heads tall; the jaw is slim. The
 * chin lies before the neck, so `back` comes forward.
 * up, half breadth, front, back, where it is broadest */
static const float SKULL[][5] = {
    {  0.1060f, 0.0060f, -0.0040f, -0.0160f, -0.0100f },
    {  0.1020f, 0.0260f,  0.0180f, -0.0400f, -0.0120f },
    {  0.0920f, 0.0450f,  0.0420f, -0.0620f, -0.0120f },
    {  0.0750f, 0.0600f,  0.0640f, -0.0800f, -0.0120f },
    {  0.0550f, 0.0680f,  0.0775f, -0.0900f, -0.0100f },
    {  0.0300f, 0.0715f,  0.0845f, -0.0940f, -0.0080f },
    {  0.0100f, 0.0712f,  0.0865f, -0.0930f, -0.0060f },
    { -0.0100f, 0.0680f,  0.0850f, -0.0890f, -0.0040f },
    { -0.0280f, 0.0635f,  0.0845f, -0.0800f,  0.0000f },
    { -0.0450f, 0.0565f,  0.0835f, -0.0660f,  0.0040f },
    { -0.0600f, 0.0527f,  0.0825f, -0.0480f,  0.0100f },
    { -0.0740f, 0.0443f,  0.0805f, -0.0260f,  0.0180f },
    { -0.0880f, 0.0354f,  0.0785f,  0.0000f,  0.0300f },
    { -0.0990f, 0.0268f,  0.0755f,  0.0200f,  0.0400f },
    { -0.1080f, 0.0186f,  0.0690f,  0.0340f,  0.0480f },
    { -0.1140f, 0.0110f,  0.0590f,  0.0440f,  0.0510f },
    { -0.1155f, 0.0010f,  0.0520f,  0.0505f,  0.0513f },
};
/* What stands out of the oval: to the side, up, by how much, half its size to the side and up. */
static const float FACE_RELIEF[][5] = {
    { 0.0300f,  0.0215f,  0.0026f, 0.0190f, 0.0065f }, /* the brow ridge */
    { 0.0305f,  0.0030f, -0.0060f, 0.0165f, 0.0095f }, /* the sockets */
    { 0.0470f, -0.0210f,  0.0040f, 0.0170f, 0.0120f }, /* cheekbones */
    { 0.0640f,  0.0330f, -0.0020f, 0.0120f, 0.0180f }, /* temples */
};
/* the nose: up, how far out, half its breadth */
static const float NOSE[][3] = {
    {  0.030f, 0.0000f, 0.0120f }, {  0.014f, 0.0016f, 0.0078f }, {  0.004f, 0.0040f, 0.0068f },
    { -0.012f, 0.0092f, 0.0076f }, { -0.026f, 0.0130f, 0.0095f }, { -0.036f, 0.0145f, 0.0120f },
    { -0.046f, 0.0060f, 0.0140f }, { -0.056f, 0.0000f, 0.0140f },
};
/* where the hair begins: degrees round the head from the front, up; over the ear and down behind */
static const float HAIRLINE[][2] = {
    { 0, 0.066f }, { 20, 0.065f }, { 40, 0.058f }, { 54, 0.043f }, { 66, 0.026f }, { 74, 0.012f },
    { 80, 0.010f }, { 87, 0.018f }, { 96, 0.018f }, { 103, 0.000f }, { 110, -0.026f },
    { 120, -0.046f }, { 160, -0.066f }, { 180, -0.070f },
};
/* clang-format on */

#define EYE_COLS 9
#define EYE_ROWS 5
#define EYE_LIFT_M 0.0020f /* off her skin */
#define EYE_SLANT 0.13f    /* its outer corner is higher */
#define EYE_TILT 0.25f     /* it looks up a little, to where she is seen from */

/* the hair combed back over the skull: an egg round this middle */
static const Vec3 HAIR_MIDDLE_M = { -0.010f, 0, 0.004f };
#define HAIR_FRONT_M 0.0945f
#define HAIR_BACK_M 0.099f
#define HAIR_SIDE_M 0.080f
#define HAIR_UP_M 0.111f
#define HAIR_LIFT_M 0.0025f    /* where it begins, over the skin */
#define HAIR_RIDGE_DEEP 0.006f /* as a comb leaves it; the hairs themselves are painted */
#define HAIR_TIED_M 0.016f     /* the radius of the hair where it is tied */
#define HAIR_TIED_FROM 0.72f   /* from this share of its way it draws together */

typedef struct { /* a strand of hair, thin at its end */
    Vec3 way[5]; /* (forward, left, up) */
    float wide_m, thick_m;
} HairLock;
/* two on each side hang before her ears, over the scarf; to her left, the others are their mirror
 * image */
static const HairLock LOOSE[] = {
    { { { 0.024f, 0.0560f, 0.066f },
        { 0.042f, 0.0735f, 0.030f },
        { 0.052f, 0.0850f, -0.025f },
        { 0.054f, 0.0880f, -0.062f },
        { 0.053f, 0.0860f, -0.104f } },
      0.0036f,
      0.0020f },
    { { { 0.016f, 0.0600f, 0.062f },
        { 0.033f, 0.0765f, 0.024f },
        { 0.044f, 0.0900f, -0.022f },
        { 0.043f, 0.0930f, -0.046f },
        { 0.042f, 0.0930f, -0.074f } },
      0.0024f,
      0.0015f },
};
#define PARTED_DEG 13.0f /* to her left */

/* One loop of the bow, from the knot to her left and up: how far, half its height and depth. */
static const float BOW_LOOP[][3] = {
    { 0.000f, 0.0040f, 0.0030f }, { 0.010f, 0.0070f, 0.0050f }, { 0.024f, 0.0120f, 0.0070f },
    { 0.038f, 0.0145f, 0.0075f }, { 0.050f, 0.0120f, 0.0065f }, { 0.057f, 0.0065f, 0.0045f },
    { 0.060f, 0.0004f, 0.0004f },
};
static const Vec3 BOW_LOOP_WAY = { -0.38f, 0.90f, -0.20f };
#define BOW_KNOT_M 0.0160f

static void cut_face(void);
static Vec3 skull_at(float turn_rad, float up_m);
static void cut_eye(int32_t side);
static void cut_hair(void);
static Vec3 hairline_at(float turn_rad);
static Vec3 hair_at(Vec3 from, float turn_rad, float back);
static Vec3 on_egg(Vec3 at);
static Vec3 off_egg(Vec3 at);
static void cut_ear(int32_t side);
static float face_relief(float left_m, float up_m);
static Vec3 face_at(float turn_rad, float up_m);
static void cut_strands(const HairLock *locks, int32_t count, bool are_loose);
static void cut_loose(int32_t side);
static void cut_fringe(void);
static void cut_wisps(void);
static float any(int32_t nth, int32_t of);
static void cut_bow(void);

void hero_head_cut(void) {
    cut_face();
    cut_ear(SIDE_LEFT);
    cut_ear(SIDE_RIGHT);
    cut_hair();
    cut_fringe();
    cut_wisps();
    cut_loose(SIDE_LEFT);
    cut_loose(SIDE_RIGHT);
    cut_bow();
    cut_eye(SIDE_LEFT);
    cut_eye(SIDE_RIGHT);
}

void hero_head_put(FormFitting *fit, const FormFrame *head, const FormFrame *loose, bool has_hat) {
    for (int32_t i = 0; i < 6; i++) { /* her face, her ears, her hair */
        form_put(fit, head);
    }
    form_put_between(fit, head, loose);
    form_put_between(fit, head, loose);
    for (int32_t i = 0; i < 3; i++) { /* the loops and the knot of the bow */
        if (has_hat) {
            form_put_nothing(fit, head->at);
        } else {
            form_put(fit, head);
        }
    }
    form_put(fit, head); /* her eyes */
    form_put(fit, head);
}

/* the whole head: skin, and most of it lies under hair and scarf */
static void cut_face(void) {
    Vec3 points[FACE_COLS * FACE_ROWS];
    Vec2 places[(FACE_COLS + 1) * FACE_ROWS];
    const int32_t last = SHAPE_COUNT(SKULL) - 1;
    for (int32_t i = 0; i < (FACE_COLS + 1) * FACE_ROWS; i++) {
        const int32_t col = i % (FACE_COLS + 1), row = i / (FACE_COLS + 1);
        const float t = (float)row / (FACE_ROWS - 1), down = t + 0.095f * sinf(TAU_F * t);
        /* the first column is behind her */
        const float s = 2 * (float)col / FACE_COLS - 1;
        const float turn_rad = PI_F * lerpf(s, s * s * s, 0.62f);
        Vec3 at = face_at(turn_rad, lerpf(SKULL[0][0], SKULL[last][0], down));
        places[i] = (Vec2){ 0.5f + at.y / FACE_SQUARE_M, 0.5f - at.z / FACE_SQUARE_M };
        /* under her hair the skull lies deeper: it must not come through */
        float hair_up_m;
        shape_measure(HAIRLINE[0], SHAPE_COUNT(HAIRLINE), 2, fabsf(turn_rad) / SHAPE_RAD,
                      &hair_up_m);
        const float deeper = 1 - 0.13f * shape_smooth(0.004f, 0.022f, at.z - hair_up_m);
        at = vec3_add(HAIR_MIDDLE_M, vec3_scale(vec3_sub(at, HAIR_MIDDLE_M), deeper));
        if (col < FACE_COLS) {
            points[col + row * FACE_COLS] = at;
        }
    }
    const FormCut cut = { FACE_COLS, FACE_ROWS, true, STUFF_FACE };
    form_cut(&cut, points);
    form_set_far(2, 2, FACE_ROWS);
    form_set_places(places);
}

static Vec3 face_at(float turn_rad, float up_m) {
    Vec3 at = skull_at(turn_rad, up_m);
    const float ahead = cosf(turn_rad), out_m = face_relief(at.y, up_m);
    at.x += out_m * shape_smooth(0.0f, 0.45f, ahead);
    return at;
}

static float face_relief(float left_m, float up_m) {
    const float aside_m = fabsf(left_m);
    float nose[2];
    shape_measure(NOSE[0], SHAPE_COUNT(NOSE), 3, up_m, nose);
    float out_m = nose[0] * shape_bell(left_m, nose[1]);
    for (int32_t i = 0; i < SHAPE_COUNT(FACE_RELIEF); i++) {
        const float *f = FACE_RELIEF[i];
        out_m += f[2] * shape_bell(up_m - f[1], f[4]) * shape_bell(aside_m - f[0], f[3]);
    }
    return out_m;
}

/* A shell that leans back and stands off her head behind, its rim rolled in. */
static void cut_ear(int32_t side) {
    static const float RISES[EAR_ROWS] = { -0.0050f, -0.0048f, -0.0035f, 0.0005f, 0.0030f,
                                           0.0022f,  0.0050f,  0.0045f,  -0.0060f };
    static const float REACH[EAR_ROWS] = {
        0.02f, 0.25f, 0.42f, 0.54f, 0.64f, 0.76f, 0.88f, 1, 0.94f
    };
    const float out = side_sign(side);
    const Vec3 middle = { -0.013f, 0.0735f * out, 0.002f };
    const Vec3 up = { -0.17f, 0, 0.985f }, fwd = { 0.90f, -0.40f * out, 0.155f };
    const Vec3 off = { 0.38f, 0.92f * out, 0.06f };
    Vec3 points[EAR_COLS * EAR_ROWS];
    Vec2 places[(EAR_COLS + 1) * EAR_ROWS];
    for (int32_t i = 0; i < EAR_COLS * EAR_ROWS; i++) {
        const float turn = out * TAU_F * (float)(i % EAR_COLS) / EAR_COLS;
        const int32_t row = i / EAR_COLS;
        const float c = cosf(turn), n = sinf(turn); /* to the front n > 0 */
        const float high_m = c > 0 ? 0.026f : 0.026f,
                    wide_m = lerpf(0.0140f, 0.0090f, fmaxf(-c, 0));
        const float rise_m = RISES[row] * (n > 0.5f && row > 3 ? 0.35f : 1);
        points[i] = vec3_add(middle, vec3_add(vec3_scale(up, high_m * REACH[row] * c),
                                              vec3_add(vec3_scale(fwd, wide_m * REACH[row] * n),
                                                       vec3_scale(off, rise_m))));
    }
    for (int32_t i = 0; i < (EAR_COLS + 1) * EAR_ROWS; i++) {
        places[i] = (Vec2){ 1, 0.5f };
    }
    const FormCut cut = { EAR_COLS, EAR_ROWS, true, STUFF_FACE };
    form_cut(&cut, points);
    form_set_far(2, 2, EAR_ROWS);
    form_set_places(places);
}

/* the oval of her head */
static Vec3 skull_at(float turn_rad, float up_m) {
    float m[4];
    shape_measure(SKULL[0], SHAPE_COUNT(SKULL), 5, up_m, m);
    const float ahead = cosf(turn_rad), aside = sinf(turn_rad);
    const float reach_m = ahead > 0 ? m[1] - m[3] : m[3] - m[2];
    const float flat = ahead > 0 ? powf(ahead, 0.86f) : ahead; /* a face is flatter than an oval */
    return (Vec3){ m[3] + reach_m * flat, m[0] * aside, up_m };
}

/* A patch on her skin; her.glsl paints the eye on it. */
static void cut_eye(int32_t side) {
    Vec3 points[EYE_COLS * EYE_ROWS];
    Vec2 places[EYE_COLS * EYE_ROWS];
    for (int32_t i = 0; i < EYE_COLS * EYE_ROWS; i++) {
        const float right = 2 * (float)(i % EYE_COLS) / (EYE_COLS - 1) - 1;
        const float over = 1 - 2 * (float)(i / EYE_COLS) / (EYE_ROWS - 1);
        const float left_m = HEAD_EYE_M.y * side_sign(side) + right * HEAD_EYE_HALF_M.x;
        const float outer = right * side_sign(side);
        const float up_m =
            HEAD_EYE_M.z + over * HEAD_EYE_HALF_M.y + EYE_SLANT * outer * HEAD_EYE_HALF_M.x;
        const Vec3 skin = face_at(asinf(clampf(left_m / 0.0712f, -1, 1)), HEAD_EYE_M.z);
        points[i] =
            (Vec3){ skin.x + EYE_LIFT_M - EYE_TILT * over * HEAD_EYE_HALF_M.y, left_m, up_m };
        places[i] = (Vec2){ 0.5f + 0.5f * outer, 0.5f - 0.5f * over };
    }
    const FormCut cut = { EYE_COLS, EYE_ROWS, false, STUFF_EYE };
    form_cut(&cut, points);
    form_set_places(places);
}

/* From the hairline to where it is tied: a column is a strand. */
static void cut_hair(void) {
    Vec3 points[HAIR_COLS * HAIR_ROWS];
    for (int32_t col = 0; col < HAIR_COLS; col++) {
        const float turn_rad = PI_F - TAU_F * (float)col / HAIR_COLS;
        const Vec3 from = hairline_at(turn_rad);
        for (int32_t row = 0; row < HAIR_ROWS; row++) {
            points[col + row * HAIR_COLS] = hair_at(from, turn_rad, (float)row / (HAIR_ROWS - 1));
        }
    }
    const FormCut cut = { HAIR_COLS, HAIR_ROWS, true, STUFF_HAIR };
    form_cut(&cut, points);
    form_set_far(2, 2, HAIR_ROWS);
}

static Vec3 hairline_at(float turn_rad) {
    float up_m;
    shape_measure(HAIRLINE[0], SHAPE_COUNT(HAIRLINE), 2, fabsf(turn_rad) / SHAPE_RAD, &up_m);
    up_m += 0.0016f * sinf(11 * turn_rad + 1) + 0.0010f * sinf(27 * turn_rad); /* no ruler */
    const Vec3 skin = skull_at(turn_rad, up_m);
    const Vec3 out = vec3_norm((Vec3){ cosf(turn_rad), sinf(turn_rad), 0 });
    return vec3_add(skin, vec3_scale(out, HAIR_LIFT_M));
}

/* along the great circle of the egg, off the skin at once, into the round of the tie at last */
static Vec3 hair_at(Vec3 from, float turn_rad, float back) {
    const Vec3 p = on_egg(from), q = on_egg(HEAD_TIE_M);
    const float high = vec3_len(p);
    const Vec3 a = vec3_scale(p, 1 / high), b = vec3_norm(q);
    const float whole_rad = acosf(clampf(vec3_dot(a, b), -1, 1));
    const float s = fmaxf(sinf(whole_rad), 1e-3f);
    const Vec3 way = vec3_add(vec3_scale(a, sinf((1 - back) * whole_rad) / s),
                              vec3_scale(b, sinf(back * whole_rad) / s));
    const float ridge = HAIR_RIDGE_DEEP * shape_smooth(0, 0.15f, back) *
                        (sinf(17 * turn_rad + 2 * back) + 0.7f * sinf(29 * turn_rad + 1) +
                         0.3f * sinf(7 * turn_rad + 2));
    const float radius = lerpf(high, 1 + ridge, shape_smooth(-0.05f, 0.22f, back));
    const Vec3 combed = off_egg(vec3_scale(way, radius));

    /* it comes to the tie from the side it starts on: so no two hairs cross on the way */
    const Vec3 side = vec3_sub(a, vec3_scale(b, vec3_dot(a, b)));
    const Vec3 round =
        vec3_norm((Vec3){ side.x * HAIR_BACK_M, side.y * HAIR_SIDE_M, side.z * HAIR_UP_M });
    const Vec3 tied = vec3_add(HEAD_TIE_M, vec3_scale(round, HAIR_TIED_M));
    return vec3_lerp(combed, tied, shape_smooth(HAIR_TIED_FROM, 1, back));
}

static Vec3 on_egg(Vec3 at) {
    const Vec3 way = vec3_sub(at, HAIR_MIDDLE_M);
    return (Vec3){ way.x / (way.x > 0 ? HAIR_FRONT_M : HAIR_BACK_M), way.y / HAIR_SIDE_M,
                   way.z / HAIR_UP_M };
}

static Vec3 off_egg(Vec3 at) {
    return vec3_add(HAIR_MIDDLE_M, (Vec3){ at.x * (at.x > 0 ? HAIR_FRONT_M : HAIR_BACK_M),
                                           at.y * HAIR_SIDE_M, at.z * HAIR_UP_M });
}

/* One form for all of them: each begins and ends in a point, so nothing is seen of the way from one
 * to the next. */
static void cut_strands(const HairLock *locks, int32_t count, bool are_loose) {
    enum { MOST = FORM_POINTS_MAX / (STRAND_COLS + 1) / STRAND_ROWS };
    MeshRing rings[MOST * STRAND_ROWS];
    Vec3 points[MOST * STRAND_ROWS * STRAND_COLS];
    float shares[MOST * STRAND_ROWS * STRAND_COLS];
    for (int32_t i = 0; i < count * STRAND_ROWS; i++) {
        const HairLock *lock = &locks[i / STRAND_ROWS];
        const int32_t row = i % STRAND_ROWS;
        const float t = (float)row / (STRAND_ROWS - 1);
        const Vec3 at = shape_way(lock->way, 5, t);
        const Vec3 along = vec3_sub(shape_way(lock->way, 5, fminf(t + 0.04f, 1)),
                                    shape_way(lock->way, 5, fmaxf(t - 0.04f, 0)));
        const Vec3 off_head = vec3_norm((Vec3){ at.x + 0.02f, at.y, fmaxf(at.z, 0) });
        const bool is_end = row == 0 || row == STRAND_ROWS - 1;
        const float wide = is_end ? 1e-3f
                                  : (0.75f + 0.25f * shape_smooth(0, 0.4f, t)) *
                                        powf(1 - t, 0.55f) * (1 + 0.5f * t);
        rings[i] = shape_ring(
            at, along, vec3_cross(along, off_head),
            (Vec2){ lock->wide_m * wide, lock->thick_m * wide * shape_smooth(-0.1f, 0.5f, t) });
        for (int32_t col = 0; col < STRAND_COLS; col++) {
            shares[col + i * STRAND_COLS] = are_loose ? t * t : 0;
        }
    }
    mesh_net_round(rings, count * STRAND_ROWS, STRAND_COLS, points);
    const FormCut cut = { STRAND_COLS, count * STRAND_ROWS, true, STUFF_HAIR };
    form_cut(&cut, points);
    form_set_far(2, 3, STRAND_ROWS);
    form_set_shares(shares);
}

static void cut_loose(int32_t side) {
    HairLock locks[SHAPE_COUNT(LOOSE)];
    for (int32_t i = 0; i < SHAPE_COUNT(LOOSE); i++) {
        locks[i] = LOOSE[i];
        for (int32_t k = 0; k < 5; k++) {
            locks[i].way[k].y *= side_sign(side);
            locks[i].way[k].z +=
                side == SIDE_LEFT || k < 2 ? 0 : 0.004f * (float)(k - 1); /* no mirror */
        }
    }
    cut_strands(locks, SHAPE_COUNT(LOOSE), true);
}

/* 0 .. 1 */
static float any(int32_t nth, int32_t of) {
    return hash_unit(nth, of, 0x68616972u);
}

/* Out of the hairline, forward and down to her brows, away from the parting; longer to the sides,
 * no two alike, and between them her forehead is seen. */
static void cut_fringe(void) {
    HairLock locks[FRINGE];
    for (int32_t i = 0; i < FRINGE; i++) {
        const int32_t layer = i % 3; /* 0 lies nearest to her skin and is the longest */
        const float from_deg = lerpf(-61, 61, ((float)i + 0.9f * any(i, 0)) / FRINGE);
        const float away = from_deg < PARTED_DEG ? -1.0f : 1.0f;
        const float to_deg = from_deg + away * lerpf(3, 20, any(i, 1));
        const float aside = shape_smooth(18, 62, fabsf(to_deg));
        const float is_long = any(i, 12) > 0.84f ? 0.010f : 0;
        const float end_up_m = lerpf(0.030f, -0.004f, aside) + 0.0065f * (float)layer +
                               (0.017f * (any(i, 2) - 0.4f) - is_long) * (1 - 0.6f * aside);
        const Vec3 root = hairline_at(from_deg * SHAPE_RAD);
        const float back = lerpf(0.10f, 0.42f, any(i, 11));
        for (int32_t k = 0; k < 2; k++) { /* it comes out of the combed hair by and by */
            const Vec3 at = hair_at(root, from_deg * SHAPE_RAD, k == 0 ? back : 0.45f * back);
            const float off_m = k == 0 ? -0.0025f : 0.0006f + 0.0009f * (float)layer;
            locks[i].way[k] =
                vec3_add(at, vec3_scale(vec3_norm(vec3_sub(at, HAIR_MIDDLE_M)), off_m));
        }
        for (int32_t k = 2; k < 5; k++) {
            const float t = (float)(k - 1) / 3, deg = lerpf(from_deg, to_deg, t * t);
            const float up_m = lerpf(root.z + 0.012f, end_up_m, powf(t, 1.15f));
            const float off_m =
                lerpf(0.0085f, 0.0040f, t) + 0.0016f * (float)layer + 0.0015f * any(i, 3);
            const Vec3 skin = face_at(deg * SHAPE_RAD, up_m);
            locks[i].way[k] = vec3_add(
                skin, vec3_scale((Vec3){ cosf(deg * SHAPE_RAD), sinf(deg * SHAPE_RAD), 0 }, off_m));
        }
        locks[i].wide_m = lerpf(0.0011f, 0.0056f, any(i, 4) * any(i, 5));
        locks[i].thick_m = 0.0011f + 0.25f * locks[i].wide_m;
    }
    cut_strands(locks, FRINGE, false);
}

/* single hairs that will not lie with the others */
static void cut_wisps(void) {
    HairLock locks[WISPS];
    for (int32_t i = 0; i < WISPS; i++) {
        const float turn_rad = side_sign(i % 2) * PI_F * lerpf(0.16f, 0.95f, any(i, 6));
        const float from = lerpf(0.05f, 0.70f, any(i, 7)), goes = lerpf(0.12f, 0.28f, any(i, 8));
        const Vec3 root = hairline_at(turn_rad);
        for (int32_t k = 0; k < 5; k++) {
            const float t = (float)k / 4;
            const Vec3 at = hair_at(root, turn_rad + 0.10f * t * (any(i, 9) - 0.5f),
                                    fminf(from + goes * t, 0.97f));
            const Vec3 out = vec3_norm(vec3_sub(at, HAIR_MIDDLE_M));
            locks[i].way[k] =
                vec3_add(at, vec3_scale(out, lerpf(-0.001f, lerpf(0.002f, 0.009f, any(i, 10)), t)));
        }
        locks[i].wide_m = locks[i].thick_m = 0.00045f;
    }
    cut_strands(locks, WISPS, false);
}

static void cut_bow(void) {
    Vec3 points[LOOP_ROWS * LOOP_COLS];
    MeshRing rings[LOOP_ROWS];
    const FormCut cut = { LOOP_COLS, LOOP_ROWS, true, STUFF_SASH };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 way = { BOW_LOOP_WAY.x, BOW_LOOP_WAY.y * side_sign(side), BOW_LOOP_WAY.z };
        for (int32_t row = 0; row < LOOP_ROWS; row++) {
            const float along_m = BOW_LOOP[SHAPE_COUNT(BOW_LOOP) - 1][0] *
                                  sinf(PI_F / 2 * (float)row / (LOOP_ROWS - 1));
            Vec2 half_m;
            shape_measure(BOW_LOOP[0], SHAPE_COUNT(BOW_LOOP), 3, along_m, &half_m.x);
            const float droop_m = -2.2f * along_m * along_m;
            const Vec3 at = vec3_add(HEAD_BOW_M, vec3_scale(way, along_m));
            rings[row] = shape_ring((Vec3){ at.x, at.y, at.z + droop_m }, way,
                                    (Vec3){ -0.35f, 0, 1 }, half_m);
        }
        mesh_net_round(rings, LOOP_ROWS, LOOP_COLS, points);
        form_cut(&cut, points);
    }
    for (int32_t row = 0; row < LOOP_ROWS; row++) {
        const float turn = PI_F * (float)row / (LOOP_ROWS - 1);
        const float wide_m = BOW_KNOT_M * fmaxf(sinf(turn), 0.01f);
        const Vec3 at = vec3_add(HEAD_BOW_M, (Vec3){ 0, -BOW_KNOT_M * cosf(turn), 0 });
        rings[row] =
            shape_ring(at, (Vec3){ 0, 1, 0 }, (Vec3){ 0, 0, 1 }, (Vec2){ wide_m * 1.2f, wide_m });
    }
    mesh_net_round(rings, LOOP_ROWS, LOOP_COLS, points);
    form_cut(&cut, points);
}
