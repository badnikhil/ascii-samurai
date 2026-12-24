#include "hero_head.h"

#include "hero_body.h"
#include "hero_mesh.h"
#include "hero_shape.h"

#define FACE_COLS 36
#define FACE_ROWS 26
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
/* Her half mask, a menpo: from the bridge of the nose to the chin and round to the ears. It juts out
 * further down, so that who looks from above sees its planes and not its edge.
 * up, half breadth, front, where it is broadest */
static const float MASK[][4] = {
    {  0.0100f, 0.0740f, 0.0880f, -0.0060f }, { -0.0200f, 0.0750f, 0.0920f, -0.0040f },
    { -0.0500f, 0.0720f, 0.0970f,  0.0000f }, { -0.0800f, 0.0640f, 0.1030f,  0.0080f },
    { -0.1050f, 0.0510f, 0.1060f,  0.0200f }, { -0.1220f, 0.0400f, 0.0990f,  0.0260f },
};
/* degrees round her head from the front: its upper and its lower edge */
static const float MASK_EDGES[][3] = {
    {   0,  0.0020f, -0.1210f }, {  9, -0.0030f, -0.1200f }, { 20, -0.0170f, -0.1160f },
    {  34, -0.0190f, -0.1060f }, { 50, -0.0110f, -0.0930f }, { 68,  0.0010f, -0.0770f },
    {  86, -0.0050f, -0.0620f }, { 100, -0.0180f, -0.0480f },
};
/* What stands out of it: to the side, up, by how much, half its size to the side and up. */
static const float MASK_RELIEF[][5] = {
    { 0.0400f, -0.0340f,  0.0075f, 0.0170f, 0.0110f }, /* cheekbones, high */
    { 0.0000f, -0.0710f, -0.0070f, 0.0270f, 0.0090f }, /* the mouth */
    { 0.0000f, -0.1040f,  0.0090f, 0.0190f, 0.0120f }, /* the chin */
    { 0.0330f, -0.0900f, -0.0045f, 0.0110f, 0.0170f }, /* hollow beside it */
};
/* the nose: up, how far out, half its breadth */
static const float MASK_NOSE[][3] = {
    {  0.002f, 0.0040f, 0.0050f }, { -0.018f, 0.0100f, 0.0065f }, { -0.036f, 0.0150f, 0.0095f },
    { -0.046f, 0.0165f, 0.0120f }, { -0.053f, 0.0080f, 0.0130f }, { -0.062f, 0.0000f, 0.0130f },
};
/* The plates that hang under its chin, the lower one wider: up, how far ahead of the middle of the
 * skull, half breadth. */
static const float THROAT[][3] = {
    { -0.1090f, 0.0680f, 0.0560f }, { -0.1380f, 0.0800f, 0.0720f },
};
/* where the hair begins: degrees round the head from the front, up */
static const float HAIRLINE[][2] = {
    { 0, 0.072f }, { 20, 0.070f }, { 40, 0.061f }, { 55, 0.044f }, { 68, 0.020f }, { 78, -0.004f },
    { 88, 0.014f }, { 100, 0.004f }, { 112, -0.022f }, { 135, -0.052f }, { 160, -0.066f },
    { 180, -0.070f },
};
/* clang-format on */

#define MASK_COLS 53
#define MASK_ROWS 40
#define MASK_ROUND_RAD (100 * SHAPE_RAD) /* so far round her head */
#define MASK_ROLL_M 0.0032f              /* its edge is rolled outwards */
#define THROAT_COLS 25
#define THROAT_ROWS 5
#define THROAT_ROUND_RAD (74 * SHAPE_RAD)
#define THROAT_HIGH_M 0.0320f /* one plate */
#define THROAT_FLARE_M 0.0110f
#define EYE_COLS 9
#define EYE_ROWS 5
#define EYE_LIFT_M 0.0045f /* off the cloth over her face */
#define EYE_SLANT 0.20f    /* its outer corner is higher */
#define EYE_TILT 0.45f     /* it looks up a little, to where she is seen from */
#define CORDS 4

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
/* over the brow and off to both sides, clear of her eyes, then beside her cheeks; from the middle
 * outwards */
static const HairLock LOCKS[] = {
    { { { 0.0300f, 0.0100f, 0.1060f },
        { 0.0660f, 0.0190f, 0.0890f },
        { 0.0870f, 0.0320f, 0.0680f },
        { 0.0850f, 0.0450f, 0.0480f },
        { 0.0740f, 0.0560f, 0.0280f } },
      0.0125f,
      0.0050f,
      false },
    { { { 0.0300f, 0.0040f, 0.1070f },
        { 0.0680f, 0.0000f, 0.0900f },
        { 0.0925f, -0.0040f, 0.0680f },
        { 0.0965f, -0.0070f, 0.0530f },
        { 0.0955f, -0.0090f, 0.0400f } },
      0.0110f,
      0.0048f,
      false },
    { { { 0.0280f, -0.0040f, 0.1070f },
        { 0.0660f, -0.0150f, 0.0890f },
        { 0.0870f, -0.0280f, 0.0680f },
        { 0.0855f, -0.0420f, 0.0480f },
        { 0.0745f, -0.0545f, 0.0270f } },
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
static Vec3 skull_at(float turn_rad, float up_m);
static void cut_mask(void);
static Vec3 mask_at(float turn_rad, float up_m);
static float mask_relief(float left_m, float up_m);
static void cut_eye(int32_t side);
static void cut_throat(int32_t nth);
static void cut_cord(int32_t nth);
static void cut_hair(void);
static Vec3 hairline_at(float turn_rad);
static Vec3 hair_at(Vec3 from, float turn_rad, float back);
static Vec3 on_egg(Vec3 at);
static Vec3 off_egg(Vec3 at);
static void cut_lock(const HairLock *lock);
static void cut_bow(void);

void hero_head_cut(void) {
    cut_face();
    cut_hair();
    for (int32_t i = 0; i < SHAPE_COUNT(LOCKS); i++) {
        cut_lock(&LOCKS[i]);
    }
    cut_bow();
    cut_mask();
    for (int32_t i = 0; i < SHAPE_COUNT(THROAT); i++) {
        cut_throat(i);
    }
    for (int32_t i = 0; i < CORDS; i++) {
        cut_cord(i);
    }
    cut_eye(SIDE_LEFT);
    cut_eye(SIDE_RIGHT);
}

void hero_head_put(FormFitting *fit, const FormFrame *head, const FormFrame *loose) {
    form_put(fit, head); /* the skull and its hair */
    form_put(fit, head);
    for (int32_t i = 0; i < SHAPE_COUNT(LOCKS); i++) {
        form_put_between(fit, head, LOCKS[i].is_loose ? loose : head);
    }
    form_put(fit, head); /* the loops and the knot of the bow */
    form_put(fit, head);
    form_put(fit, head);
    form_put(fit, head); /* the mask, its plates and its cords, her eyes */
    for (int32_t i = 0; i < SHAPE_COUNT(THROAT) + CORDS + SIDE_COUNT; i++) {
        form_put(fit, head);
    }
}

/* the whole head; what of it is not under hair or mask is wrapped in dark cloth */
static void cut_face(void) {
    Vec3 points[FACE_COLS * FACE_ROWS];
    const int32_t last = SHAPE_COUNT(SKULL) - 1;
    for (int32_t i = 0; i < FACE_COLS * FACE_ROWS; i++) {
        const float down = (float)(i / FACE_COLS) / (FACE_ROWS - 1);
        const float up_m = lerpf(SKULL[0][0], SKULL[last][0], shape_smooth(0, 1, down));
        points[i] = skull_at(TAU_F * (float)(i % FACE_COLS) / FACE_COLS, up_m);
    }
    const FormCut cut = { FACE_COLS, FACE_ROWS, true, STUFF_HOOD };
    form_cut(&cut, points);
}

/* the oval of her head, without a face on it */
static Vec3 skull_at(float turn_rad, float up_m) {
    float m[4];
    shape_measure(SKULL[0], SHAPE_COUNT(SKULL), 5, up_m, m);
    const float ahead = cosf(turn_rad), aside = sinf(turn_rad);
    const float reach_m = ahead > 0 ? m[1] - m[3] : m[3] - m[2];
    const float flat = ahead > 0 ? powf(ahead, 0.86f) : ahead; /* a face is flatter than an oval */
    return (Vec3){ m[3] + reach_m * flat, m[0] * aside, up_m };
}

/* At its edge it is rolled outwards and goes back to the skin, so that no one sees behind it. */
static void cut_mask(void) {
    Vec3 points[MASK_COLS * MASK_ROWS];
    Vec2 places[MASK_COLS * MASK_ROWS];
    for (int32_t row = 0; row < MASK_ROWS; row++) {
        const float down = clampf(((float)row - 1) / (MASK_ROWS - 3), 0, 1);
        for (int32_t col = 0; col < MASK_COLS; col++) {
            const float s = clampf(2 * ((float)col - 1) / (MASK_COLS - 3) - 1, -1, 1);
            const float turn_rad = MASK_ROUND_RAD * lerpf(s, s * s * s, 0.35f);
            const bool is_back =
                row == 0 || row == MASK_ROWS - 1 || col == 0 || col == MASK_COLS - 1;
            float edge_m[2];
            shape_measure(MASK_EDGES[0], SHAPE_COUNT(MASK_EDGES), 3, fabsf(turn_rad) / SHAPE_RAD,
                          edge_m);
            const float up_m = lerpf(edge_m[0], edge_m[1], down);
            const float ahead = cosf(turn_rad);
            const Vec3 out = { ahead, sinf(turn_rad), 0 };
            const float to_edge = fminf(fminf(down, 1 - down) * 1.4f, 1 - fabsf(s));
            Vec3 at = mask_at(turn_rad, up_m);
            if (is_back) {
                at = vec3_sub(at, vec3_scale(out, 0.018f));
            } else {
                at = vec3_add(at, vec3_scale(out, MASK_ROLL_M * shape_bell(to_edge, 0.05f)));
                at.x += mask_relief(at.y, up_m) * shape_smooth(-0.1f, 0.4f, ahead);
            }
            points[col + row * MASK_COLS] = at;
            places[col + row * MASK_COLS] = (Vec2){ 0.5f + at.y / FACE_SQUARE_M,
                                                    0.5f - up_m / FACE_SQUARE_M };
        }
    }
    const FormCut cut = { MASK_COLS, MASK_ROWS, false, STUFF_MASK };
    form_cut(&cut, points);
    form_set_places(places);
}

static Vec3 mask_at(float turn_rad, float up_m) {
    float m[3];
    shape_measure(MASK[0], SHAPE_COUNT(MASK), 4, up_m, m);
    const float ahead = cosf(turn_rad);
    const float flat = ahead > 0 ? powf(ahead, 0.80f) : ahead;
    return (Vec3){ m[2] + (m[1] - m[2]) * flat, m[0] * sinf(turn_rad), up_m };
}

static float mask_relief(float left_m, float up_m) {
    const float aside_m = fabsf(left_m);
    float nose[2];
    shape_measure(MASK_NOSE[0], SHAPE_COUNT(MASK_NOSE), 3, up_m, nose);
    float out_m = nose[0] * shape_bell(left_m, nose[1]);
    for (int32_t i = 0; i < SHAPE_COUNT(MASK_RELIEF); i++) {
        const float *f = MASK_RELIEF[i];
        out_m += f[2] * shape_bell(up_m - f[1], f[4]) * shape_bell(aside_m - f[0], f[3]);
    }
    return out_m;
}

/* A patch on the dark cloth between hair and mask; her.glsl paints the eye on it. */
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
        const Vec3 skin = skull_at(asinf(clampf(left_m / 0.0712f, -1, 1)), HEAD_EYE_M.z);
        points[i] =
            (Vec3){ skin.x + EYE_LIFT_M - EYE_TILT * over * HEAD_EYE_HALF_M.y, left_m, up_m };
        places[i] = (Vec2){ 0.5f + 0.5f * outer, 0.5f - 0.5f * over };
    }
    const FormCut cut = { EYE_COLS, EYE_ROWS, false, STUFF_EYE };
    form_cut(&cut, points);
    form_set_places(places);
}

static void cut_throat(int32_t nth) {
    Vec3 points[THROAT_COLS * THROAT_ROWS];
    const float *top = THROAT[nth];
    for (int32_t row = 0; row < THROAT_ROWS; row++) {
        const float down = clampf(((float)row - 1) / (THROAT_ROWS - 3), 0, 1);
        const float lift_m = row == 0 || row == THROAT_ROWS - 1 ? -0.004f : THROAT_FLARE_M * down;
        for (int32_t col = 0; col < THROAT_COLS; col++) {
            const float s = 2 * (float)col / (THROAT_COLS - 1) - 1;
            const float turn_rad = THROAT_ROUND_RAD * s;
            points[col + row * THROAT_COLS] =
                (Vec3){ (top[1] + lift_m) * cosf(turn_rad) - 0.012f * s * s,
                        (top[2] + lift_m) * sinf(turn_rad),
                        top[0] - THROAT_HIGH_M * down + 0.010f * s * s };
        }
    }
    const FormCut cut = { THROAT_COLS, THROAT_ROWS, false, STUFF_THROAT };
    form_cut(&cut, points);
}

/* Two on each side, from the edge of the mask over her hair to the back of her head. */
static void cut_cord(int32_t nth) {
    enum { ROWS = 20, COLS = 6 };
    MeshRing rings[ROWS];
    Vec3 points[ROWS * COLS];
    const float out = side_sign(nth % 2), from_up_m = nth < 2 ? -0.016f : -0.044f;
    for (int32_t row = 0; row < ROWS; row++) {
        const float t = (float)row / (ROWS - 1);
        const float turn_rad = lerpf(MASK_ROUND_RAD - 0.10f, PI_F, t);
        const float up_m = lerpf(from_up_m, -0.012f, shape_smooth(0, 1, t));
        const Vec3 way = vec3_norm((Vec3){ cosf(turn_rad), sinf(turn_rad) * out, up_m / 0.10f });
        const Vec3 on_hair = off_egg(vec3_scale(way, 1.035f));
        const Vec3 on_skin =
            vec3_add(skull_at(turn_rad * out, up_m), (Vec3){ 0.010f * way.x, 0.010f * way.y, 0 });
        const Vec3 at = fabsf(on_hair.y) + fabsf(on_hair.x) > fabsf(on_skin.y) + fabsf(on_skin.x)
                            ? on_hair
                            : on_skin;
        const Vec3 along = { -sinf(turn_rad), cosf(turn_rad) * out, 0 };
        rings[row] = shape_ring(at, along, (Vec3){ 0, 0, 1 }, (Vec2){ 0.0042f, 0.0042f });
    }
    mesh_net_round(rings, ROWS, COLS, points);
    const FormCut cut = { COLS, ROWS, true, STUFF_SASH };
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
    const FormCut cut = { HAIR_COLS, HAIR_ROWS, true, STUFF_HAIR };
    form_cut(&cut, points);
}

static Vec3 hairline_at(float turn_rad) {
    float up_m;
    shape_measure(HAIRLINE[0], SHAPE_COUNT(HAIRLINE), 2, fabsf(turn_rad) / SHAPE_RAD, &up_m);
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
    const FormCut cut = { LOCK_COLS, LOCK_ROWS, true, STUFF_HAIR };
    form_cut(&cut, points);
    form_set_shares(shares);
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
