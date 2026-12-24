#include "hero_head.h"

#include "hero_body.h"
#include "hero_mesh.h"
#include "hero_shape.h"

#define FACE_COLS 54
#define FACE_CROWDED 0.55f /* its columns stand closer in front: 0 evenly .. 1 */
#define EAR_COLS 12
#define EAR_RINGS 9
#define HAIR_COLS 48
#define HAIR_ROWS 18
#define LOCK_COLS 8
#define LOCK_ROWS 12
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
    { -0.0100f, 0.0698f,  0.0850f, -0.0890f, -0.0040f },
    { -0.0280f, 0.0668f,  0.0845f, -0.0800f,  0.0000f },
    { -0.0450f, 0.0598f,  0.0835f, -0.0660f,  0.0040f },
    { -0.0600f, 0.0527f,  0.0825f, -0.0480f,  0.0100f },
    { -0.0740f, 0.0443f,  0.0805f, -0.0260f,  0.0180f },
    { -0.0880f, 0.0354f,  0.0785f,  0.0000f,  0.0300f },
    { -0.0990f, 0.0268f,  0.0755f,  0.0200f,  0.0400f },
    { -0.1080f, 0.0186f,  0.0690f,  0.0340f,  0.0480f },
    { -0.1140f, 0.0110f,  0.0590f,  0.0440f,  0.0510f },
    { -0.1155f, 0.0010f,  0.0520f,  0.0505f,  0.0513f },
};
/* how high the rows of its net lie: close together where the features are */
static const float FACE_ROW_UP_M[] = {
    0.1060f, 0.1020f, 0.0920f, 0.0780f, 0.0640f, 0.0500f, 0.0380f, 0.0280f, 0.0200f, 0.0140f,
    0.0090f, 0.0050f, 0.0010f, -0.0030f, -0.0070f, -0.0110f, -0.0160f, -0.0220f, -0.0280f, -0.0340f,
    -0.0380f, -0.0420f, -0.0455f, -0.0490f, -0.0520f,
    -0.0550f, -0.0580f, -0.0605f, -0.0625f, -0.0650f,
    -0.0685f, -0.0735f, -0.0800f, -0.0860f, -0.0920f,
    -0.0980f, -0.1040f, -0.1090f, -0.1130f, -0.1155f,
};
/* the ridge of the nose: up, how far it stands out, half its breadth */
static const float NOSE[][3] = {
    {  0.014f, 0.0000f, 0.0080f }, {  0.002f, 0.0018f, 0.0078f }, { -0.012f, 0.0055f, 0.0070f },
    { -0.026f, 0.0105f, 0.0066f }, { -0.035f, 0.0148f, 0.0068f }, { -0.0395f, 0.0142f, 0.0072f },
    { -0.044f, 0.0065f, 0.0076f }, { -0.048f, 0.0008f, 0.0080f }, { -0.052f, 0.0000f, 0.0080f },
};
/* what else stands out of the oval of her face, or lies deeper: to the side, up, by how much, half
 * its size to the side and up; those beside the middle are there on both sides */
static const float FEATURES[][5] = {
    { 0.0100f, -0.0410f,  0.0038f, 0.0042f, 0.0042f }, /* wings of the nose */
    { 0.0310f, -0.0010f, -0.0060f, 0.0170f, 0.0110f }, /* the hollow of the eye */
    { 0.0310f, -0.0030f,  0.0040f, 0.0120f, 0.0070f }, /* and the lids over the ball in it */
    { 0.0300f,  0.0160f,  0.0012f, 0.0180f, 0.0060f }, /* the brow */
    { 0.0400f, -0.0300f,  0.0035f, 0.0170f, 0.0150f }, /* cheekbone */
    { 0.0000f, -0.0605f,  0.0030f, 0.0200f, 0.0130f }, /* round the mouth */
    { 0.0045f, -0.0572f,  0.0032f, 0.0080f, 0.0032f }, /* the upper lip, a bow */
    { 0.0000f, -0.0667f,  0.0042f, 0.0110f, 0.0036f }, /* the lower one, fuller */
    { 0.0000f, -0.0615f, -0.0036f, 0.0170f, 0.0016f }, /* between them */
    { 0.0000f, -0.0760f, -0.0025f, 0.0140f, 0.0040f }, /* under the lip */
    { 0.0000f, -0.0970f,  0.0040f, 0.0130f, 0.0100f }, /* chin */
};
/* where the hair begins: degrees round the head from the front, up */
static const float HAIRLINE[][2] = {
    { 0, 0.072f }, { 20, 0.070f }, { 40, 0.061f }, { 55, 0.044f }, { 68, 0.020f }, { 78, -0.004f },
    { 88, 0.014f }, { 100, 0.004f }, { 112, -0.022f }, { 135, -0.052f }, { 160, -0.066f },
    { 180, -0.070f },
};
/* clang-format on */

/* the hair combed back over the skull: an egg round this middle */
static const Vec3 HAIR_MIDDLE_M = { -0.010f, 0, 0.004f };
#define HAIR_FRONT_M 0.099f
#define HAIR_BACK_M 0.099f
#define HAIR_SIDE_M 0.082f
#define HAIR_UP_M 0.111f
#define HAIR_LIFT_M 0.0025f /* where it begins, over the skin */
#define HAIR_RIDGES 16      /* round her head, as a comb leaves them */
#define HAIR_RIDGE_DEEP 0.022f
#define HAIR_TIED_M 0.016f   /* the radius of the hair where it is tied */
#define HAIR_TIED_FROM 0.72f /* from this share of its way it draws together */
/* the way the tail starts, as the rod of hero_body.h that the cloth hangs on */
static const Vec3 HAIR_TAIL_WAY = { -0.910f, 0, -0.414f };

typedef struct { /* a strand that lies before the rest */
    Vec3 way[5]; /* (forward, left, up) */
    float wide_m, thick_m;
    bool is_loose; /* its end swings */
} HairLock;
/* over the brow, parted a little to her left, then beside her cheeks; from the middle outwards */
static const HairLock LOCKS[] = {
    { { { 0.030f, 0.010f, 0.106f },
        { 0.066f, 0.018f, 0.088f },
        { 0.090f, 0.028f, 0.060f },
        { 0.092f, 0.040f, 0.034f },
        { 0.080f, 0.052f, 0.014f } },
      0.0125f,
      0.0050f,
      false },
    { { { 0.030f, 0.004f, 0.107f },
        { 0.068f, 0.000f, 0.089f },
        { 0.093f, -0.004f, 0.062f },
        { 0.0975f, -0.008f, 0.040f },
        { 0.0955f, -0.010f, 0.022f } },
      0.0110f,
      0.0048f,
      false },
    { { { 0.028f, -0.004f, 0.107f },
        { 0.066f, -0.014f, 0.088f },
        { 0.090f, -0.024f, 0.060f },
        { 0.0925f, -0.036f, 0.036f },
        { 0.082f, -0.049f, 0.016f } },
      0.0125f,
      0.0050f,
      false },
    { { { 0.022f, 0.026f, 0.103f },
        { 0.054f, 0.040f, 0.080f },
        { 0.071f, 0.054f, 0.048f },
        { 0.068f, 0.064f, 0.018f },
        { 0.060f, 0.0690f, -0.012f } },
      0.0125f,
      0.0050f,
      false },
    { { { 0.022f, -0.024f, 0.103f },
        { 0.054f, -0.038f, 0.080f },
        { 0.071f, -0.053f, 0.048f },
        { 0.068f, -0.064f, 0.018f },
        { 0.060f, -0.0690f, -0.012f } },
      0.0125f,
      0.0050f,
      false },
    { { { 0.040f, 0.056f, 0.066f },
        { 0.049f, 0.0720f, 0.020f },
        { 0.046f, 0.0755f, -0.035f },
        { 0.047f, 0.0690f, -0.090f },
        { 0.053f, 0.0600f, -0.138f } },
      0.0085f,
      0.0050f,
      true },
    { { { 0.040f, -0.056f, 0.066f },
        { 0.049f, -0.0720f, 0.020f },
        { 0.046f, -0.0755f, -0.035f },
        { 0.047f, -0.0690f, -0.090f },
        { 0.053f, -0.0600f, -0.138f } },
      0.0085f,
      0.0050f,
      true },
    { { { 0.024f, 0.062f, 0.056f },
        { 0.030f, 0.0770f, 0.012f },
        { 0.028f, 0.0800f, -0.035f },
        { 0.026f, 0.0760f, -0.080f },
        { 0.032f, 0.0700f, -0.112f } },
      0.0060f,
      0.0040f,
      true },
    { { { 0.024f, -0.062f, 0.056f },
        { 0.030f, -0.0770f, 0.012f },
        { 0.028f, -0.0800f, -0.035f },
        { 0.026f, -0.0760f, -0.080f },
        { 0.032f, -0.0700f, -0.112f } },
      0.0060f,
      0.0040f,
      true },
};

/* One loop of the bow, from the knot to her left and up: how far, half its height and depth. */
static const float BOW_LOOP[][3] = {
    { 0.000f, 0.0050f, 0.0040f }, { 0.012f, 0.0100f, 0.0070f }, { 0.030f, 0.0190f, 0.0100f },
    { 0.052f, 0.0250f, 0.0105f }, { 0.070f, 0.0215f, 0.0090f }, { 0.081f, 0.0110f, 0.0060f },
    { 0.085f, 0.0005f, 0.0005f },
};
static const Vec3 BOW_LOOP_WAY = { -0.10f, 0.94f, 0.32f };
#define BOW_KNOT_M 0.0125f

static void cut_face(void);
static bool has_face_letter(Vec2 place);
static Vec3 skin_at(float turn_rad, float up_m);
static float features_at(float left_m, float up_m);
static void cut_ear(int32_t side);
static void cut_hair(void);
static Vec3 hairline_at(float turn_rad);
static Vec3 hair_at(Vec3 from, float turn_rad, float back);
static Vec3 on_egg(Vec3 at);
static Vec3 off_egg(Vec3 at);
static void cut_lock(const HairLock *lock);
static void cut_bow(void);

void hero_head_cut(void) {
    cut_face();
    cut_ear(SIDE_LEFT);
    cut_ear(SIDE_RIGHT);
    cut_hair();
    for (int32_t i = 0; i < SHAPE_COUNT(LOCKS); i++) {
        cut_lock(&LOCKS[i]);
    }
    cut_bow();
}

void hero_head_put(FormFitting *fit, const FormFrame *head, const FormFrame *loose) {
    form_put(fit, head);
    form_put(fit, head);
    form_put(fit, head);
    form_put(fit, head);
    for (int32_t i = 0; i < SHAPE_COUNT(LOCKS); i++) {
        form_put_between(fit, head, LOCKS[i].is_loose ? loose : head);
    }
    form_put(fit, head); /* the loops and the knot of the bow */
    form_put(fit, head);
    form_put(fit, head);
}

/* the whole head, the columns crowded in front */
static void cut_face(void) {
    enum { ROWS = SHAPE_COUNT(FACE_ROW_UP_M) };
    Vec3 points[FACE_COLS * ROWS];
    Vec2 places[(FACE_COLS + 1) * ROWS];
    for (int32_t row = 0; row < ROWS; row++) {
        for (int32_t col = 0; col <= FACE_COLS; col++) {
            const float s = 2 * (float)col / FACE_COLS - 1;
            const float turn_rad = PI_F * lerpf(s, s * s * s, FACE_CROWDED);
            const Vec3 at = skin_at(turn_rad, FACE_ROW_UP_M[row]);
            if (col < FACE_COLS) {
                points[col + row * FACE_COLS] = at;
            }
            /* behind her ears the paper goes on sideways, or the face would be there again */
            const float behind_m = fmaxf(fabsf(turn_rad) - PI_F / 2, 0) * 0.07f;
            const float left_m = at.y + (turn_rad < 0 ? -behind_m : behind_m);
            places[col + row * (FACE_COLS + 1)] =
                (Vec2){ 0.5f + left_m / FACE_SQUARE_M, 0.5f - at.z / FACE_SQUARE_M };
        }
    }
    const FormCut cut = { FACE_COLS, ROWS, true, STUFF_FACE, HERO_FINE_LETTER, has_face_letter };
    form_cut(&cut, points);
    form_set_places(places);
}

/* A letter over an eye or the mouth would hide it. */
static bool has_face_letter(Vec2 place) {
    const float left_m = fabsf(place.x - 0.5f) * FACE_SQUARE_M;
    const float up_m = (0.5f - place.y) * FACE_SQUARE_M;
    const bool by_eye = left_m > 0.004f && left_m < 0.058f && up_m > -0.020f && up_m < 0.032f;
    const bool by_mouth = left_m < 0.030f && up_m < -0.041f && up_m > -0.082f;
    return !by_eye && !by_mouth;
}

static Vec3 skin_at(float turn_rad, float up_m) {
    float m[4];
    shape_measure(SKULL[0], SHAPE_COUNT(SKULL), 5, up_m, m);
    const float ahead = cosf(turn_rad), aside = sinf(turn_rad);
    const float reach_m = ahead > 0 ? m[1] - m[3] : m[3] - m[2];
    const float flat = ahead > 0 ? powf(ahead, 0.86f) : ahead; /* a face is flatter than an oval */
    Vec3 at = { m[3] + reach_m * flat, m[0] * aside, up_m };
    if (ahead > 0) {
        at.x += features_at(at.y, up_m) * shape_smooth(0, 0.35f, ahead);
    }
    return at;
}

static float features_at(float left_m, float up_m) {
    float nose[2];
    shape_measure(NOSE[0], SHAPE_COUNT(NOSE), 3, up_m, nose);
    float out_m = nose[0] * shape_bell(left_m, nose[1]);
    for (int32_t i = 0; i < SHAPE_COUNT(FEATURES); i++) {
        const float *f = FEATURES[i];
        out_m += f[2] * shape_bell(up_m - f[1], f[4]) *
                 (f[0] > 0 ? shape_bell(fabsf(left_m) - f[0], f[3]) : shape_bell(left_m, f[3]));
    }
    return out_m;
}

/* 58 mm high, leaning back a little, the rim standing off the head */
static void cut_ear(int32_t side) {
    MeshRing rings[EAR_RINGS];
    Vec3 points[EAR_RINGS * EAR_COLS];
    const float out = side_sign(side);
    const Vec3 up = vec3_norm((Vec3){ -0.22f, 0.12f * out, 1 });
    for (int32_t i = 0; i < EAR_RINGS; i++) {
        const float turn = PI_F * (float)i / (EAR_RINGS - 1);
        const float wide = fmaxf(sinf(turn), 0.01f) * (1 + 0.25f * cosf(turn));
        const Vec3 middle = vec3_add((Vec3){ -0.008f, 0.0715f * out, -0.014f },
                                     vec3_scale(up, 0.029f * cosf(turn)));
        const Vec3 rim = { -0.88f, 0.42f * out, 0 };
        rings[i] =
            shape_ring(middle, vec3_scale(up, -1), rim, (Vec2){ 0.0165f * wide, 0.0050f * wide });
    }
    mesh_net_round(rings, EAR_RINGS, EAR_COLS, points);
    const FormCut cut = { EAR_COLS, EAR_RINGS, true, STUFF_SKIN, HERO_FINE_LETTER, NULL };
    form_cut(&cut, points);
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
    const FormCut cut = { HAIR_COLS, HAIR_ROWS, true, STUFF_HAIR, 0.75f, NULL };
    form_cut(&cut, points);
}

static Vec3 hairline_at(float turn_rad) {
    float up_m;
    shape_measure(HAIRLINE[0], SHAPE_COUNT(HAIRLINE), 2, fabsf(turn_rad) / SHAPE_RAD, &up_m);
    const Vec3 skin = skin_at(turn_rad, up_m);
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
                        (fabsf(sinf(0.5f * HAIR_RIDGES * turn_rad + 3 * back)) - 0.6f);
    const float radius = lerpf(high, 1 + ridge, shape_smooth(-0.05f, 0.22f, back));
    const Vec3 combed = off_egg(vec3_scale(way, radius));

    const Vec3 up = { -HAIR_TAIL_WAY.z * -1, 0, HAIR_TAIL_WAY.x * -1 };
    const Vec3 round = vec3_add(vec3_scale(up, cosf(turn_rad)), (Vec3){ 0, sinf(turn_rad), 0 });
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

/* flat, lying along her head, thin at both ends */
static void cut_lock(const HairLock *lock) {
    MeshRing rings[LOCK_ROWS];
    Vec3 points[LOCK_ROWS * LOCK_COLS];
    float shares[LOCK_ROWS * LOCK_COLS];
    for (int32_t row = 0; row < LOCK_ROWS; row++) {
        const float t = (float)row / (LOCK_ROWS - 1);
        const Vec3 at = shape_way(lock->way, 5, t);
        const Vec3 along =
            vec3_sub(shape_way(lock->way, 5, t + 0.04f), shape_way(lock->way, 5, t - 0.04f));
        const Vec3 off_head = vec3_norm((Vec3){ at.x + 0.02f, at.y, fmaxf(at.z, 0) });
        const float full = 0.25f + 0.75f * shape_smooth(0, 0.3f, t);
        const float wide = full * sqrtf(fmaxf(1 - powf(t, 2.4f), 0.0009f));
        rings[row] = shape_ring(at, along, vec3_cross(along, off_head),
                                (Vec2){ lock->wide_m * wide, lock->thick_m * wide });
        for (int32_t col = 0; col < LOCK_COLS; col++) {
            shares[col + row * LOCK_COLS] = lock->is_loose ? t * t : 0;
        }
    }
    mesh_net_round(rings, LOCK_ROWS, LOCK_COLS, points);
    const FormCut cut = { LOCK_COLS, LOCK_ROWS, true, STUFF_HAIR, 0.42f, NULL };
    form_cut(&cut, points);
    form_set_shares(shares);
}

static void cut_bow(void) {
    Vec3 points[LOOP_ROWS * LOOP_COLS];
    MeshRing rings[LOOP_ROWS];
    const FormCut cut = { LOOP_COLS, LOOP_ROWS, true, STUFF_SASH, 0.55f, NULL };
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
