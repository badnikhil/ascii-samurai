#include "hero_scarf.h"

#include "hero_mesh.h"
#include "hero_shape.h"

#define FACE_COLS 72
#define FACE_ROWS 46
#define LOOP_COLS 64
#define LOOP_ROWS 21
#define KNOT_COLS 24
#define KNOT_ROWS 19

/* clang-format off */
/* Over nose, cheeks and jaw, from the middle of the skull: up, half breadth, front, where it is
 * broadest. Further down it stands off her, so that who looks from above sees its folds. */
static const float ROUND_FACE[][4] = {
    {  0.0100f, 0.0700f, 0.0870f, -0.0060f }, { -0.0200f, 0.0675f, 0.0900f, -0.0040f },
    { -0.0420f, 0.0630f, 0.0910f,  0.0000f }, { -0.0620f, 0.0570f, 0.0890f,  0.0050f },
    { -0.0820f, 0.0505f, 0.0905f,  0.0110f }, { -0.1020f, 0.0450f, 0.0925f,  0.0170f },
    { -0.1200f, 0.0460f, 0.0820f,  0.0140f }, { -0.1400f, 0.0520f, 0.0780f,  0.0080f },
};
/* its upper edge: degrees round her head from the front. Over the middle of the nose and her
 * cheekbones, under her ears and her hair */
static const float UPPER_EDGE[][2] = {
    { 0, -0.0120f }, { 10, -0.0140f }, { 22, -0.0205f }, { 40, -0.0240f }, { 60, -0.0225f },
    { 80, -0.0240f }, { 100, -0.0330f }, { 120, -0.0440f }, { 150, -0.0550f }, { 180, -0.0580f },
};
/* the nose and the chin under it, softer than they are: up, how far out, half its breadth */
static const float NOSE[][3] = {
    {  0.004f, 0.0030f, 0.0100f }, { -0.012f, 0.0095f, 0.0110f }, { -0.026f, 0.0155f, 0.0125f },
    { -0.037f, 0.0190f, 0.0140f }, { -0.047f, 0.0110f, 0.0170f }, { -0.060f, 0.0020f, 0.0220f },
    { -0.074f, 0.0010f, 0.0240f }, { -0.098f, 0.0070f, 0.0170f }, { -0.116f, 0.0010f, 0.0200f },
};
/* clang-format on */
#define LOWER_EDGE_M (-0.134f)
#define LAPS 2.7f     /* turns of the cloth over her face, one over the other */
#define LAP_M 0.0085f /* so far the edge of one stands off the one before */
#define FOLD_M 0.0050f

typedef struct {                  /* a loose turn round her neck, in the standing figure */
    float ahead_m, aside_m, at_m; /* half its size; its middle lies so far ahead */
    float up_m, front_m;          /* and how much lower it hangs in front */
    float thick_m, high_m;        /* half */
    float with_head, turned;      /* 0 goes with the chest .. 1 with the head */
} Loop;
static const Loop LOOPS[] = {
    { 0.076f, 0.071f, 0.014f, 0.536f, 0.014f, 0.018f, 0.022f, 0.65f, 0.0f },
    { 0.089f, 0.084f, 0.017f, 0.514f, 0.024f, 0.020f, 0.024f, 0.25f, 2.1f },
    { 0.102f, 0.095f, 0.025f, 0.497f, 0.042f, 0.017f, 0.026f, 0.00f, 4.0f },
};
static const Vec3 KNOT_M = { -0.098f, -0.080f, 0.518f };

static void cut_face(void);
static void cut_loop(const Loop *loop);
static void cut_knot(void);
static float fold(float at);
static float knot_full(float along, float round_rad);

void hero_scarf_cut(void) {
    cut_face();
    for (int32_t i = 0; i < SHAPE_COUNT(LOOPS); i++) {
        cut_loop(&LOOPS[i]);
    }
    cut_knot();
}

void hero_scarf_put(FormFitting *fit, const TrunkFrames *trunk) {
    form_put(fit, &trunk->head);
    for (int32_t i = 0; i < SHAPE_COUNT(LOOPS); i++) {
        form_put_between(fit, &trunk->chest, &trunk->head);
    }
    form_put(fit, &trunk->chest);
}

/* 0 .. 1, sharp along its back as pulled cloth is */
static float fold(float at) {
    return powf(0.5f + 0.5f * sinf(at), 2.2f);
}

/* Each turn of the cloth lies with its upper edge on the one above it. */
static void cut_face(void) {
    Vec3 points[FACE_COLS * FACE_ROWS];
    for (int32_t i = 0; i < FACE_COLS * FACE_ROWS; i++) {
        const int32_t row = i / FACE_COLS;
        const float down = clampf(((float)row - 1) / (FACE_ROWS - 2), 0, 1);
        const float turn_rad = TAU_F * (float)(i % FACE_COLS) / FACE_COLS;
        const float ahead = cosf(turn_rad), aside = sinf(turn_rad);
        const float deg = fabsf(remainderf(turn_rad, TAU_F)) / SHAPE_RAD;
        float edge_m, m[3], nose[2];
        shape_measure(UPPER_EDGE[0], SHAPE_COUNT(UPPER_EDGE), 2, deg, &edge_m);
        const float up_m = lerpf(edge_m, LOWER_EDGE_M, down);
        shape_measure(ROUND_FACE[0], SHAPE_COUNT(ROUND_FACE), 4, up_m, m);
        shape_measure(NOSE[0], SHAPE_COUNT(NOSE), 3, up_m, nose);
        const float flat = ahead > 0 ? powf(ahead, 0.82f) : ahead;
        Vec3 at = { m[2] + (m[1] - m[2]) * flat, m[0] * aside, up_m };
        at.x += ahead > 0 ? nose[0] * shape_bell(at.y, nose[1]) : 0;
        /* the turns do not lie level */
        const float lap = down * LAPS + 0.30f * sinf(turn_rad + 0.7f) * shape_smooth(0, 0.3f, down);
        const float in_lap = lap - floorf(lap);
        const float edge = shape_smooth(0, 0.10f, in_lap) * (1 - in_lap);
        /* drawn from her ears down into the front, and there they fan out */
        const float hangs_m = up_m + 0.016f * ahead + 0.006f * sinf(2 * turn_rad + 5 * lap);
        const float folds = 0.7f * fold(TAU_F * hangs_m / 0.0165f + 1.3f * sinf(3 * turn_rad)) +
                            0.3f * fold(TAU_F * hangs_m / 0.0100f + 2 * aside + 1);
        float lift_m = 0.0012f + LAP_M * edge * shape_smooth(0, 0.35f, down) +
                       FOLD_M * folds * shape_smooth(0, 0.14f, down);
        lift_m = row == 0 ? -0.012f : lift_m;
        points[i] = vec3_add(at, (Vec3){ lift_m * ahead, lift_m * aside, STAND_HEAD_M });
    }
    const FormCut cut = { FACE_COLS, FACE_ROWS, true, STUFF_SCARF };
    form_cut(&cut, points);
    form_set_far(2, 2, FACE_ROWS);
}

/* A thick soft ring, its folds wound along it as in a cloth that was turned once in the hand. */
static void cut_loop(const Loop *loop) {
    Vec3 points[LOOP_COLS * LOOP_ROWS];
    float shares[LOOP_COLS * LOOP_ROWS];
    for (int32_t i = 0; i < LOOP_COLS * LOOP_ROWS; i++) {
        const float turn_rad = TAU_F * (float)(i % LOOP_COLS) / LOOP_COLS;
        const float ahead = cosf(turn_rad), aside = sinf(turn_rad);
        const float round_rad = PI_F - TAU_F * (float)(i / LOOP_COLS) / (LOOP_ROWS - 1);
        const float wound = 3 * round_rad + 2 * turn_rad + loop->turned;
        const float full = 0.82f + 0.32f * fold(wound) +
                           0.16f * fold(2 * round_rad - 3 * turn_rad) +
                           0.08f * sinf(3 * turn_rad + loop->turned);
        const float out_m = loop->thick_m * full * cosf(round_rad);
        const float over_m = loop->high_m * full * sinf(round_rad);
        const float up_m = loop->up_m -
                           loop->front_m * (0.35f * ahead + 0.65f * ahead * fabsf(ahead)) +
                           0.005f * sinf(2 * turn_rad + loop->turned);
        points[i] = (Vec3){ loop->at_m + (loop->ahead_m + out_m) * ahead,
                            (loop->aside_m + out_m) * aside, up_m + over_m };
        shares[i] = loop->with_head;
    }
    const FormCut cut = { LOOP_COLS, LOOP_ROWS, true, STUFF_SCARF };
    form_cut(&cut, points);
    form_set_far(2, 2, LOOP_ROWS);
    form_set_shares(shares);
}

/* One turn of the cloth goes aslant over the other and is drawn in on both sides of it; what
 * comes out there is creased towards it. A share of its radius, by the way along and round it. */
static float knot_full(float along, float round_rad) {
    const float off = along - 0.5f - 0.13f * sinf(round_rad);
    const float over = shape_smooth(0.20f, 0.13f, fabsf(off));
    const float pinched = shape_bell(fabsf(off) - 0.215f, 0.045f);
    const float creases = 0.09f * sinf(6 * round_rad + 9 * off) * (1 - over);
    return 0.92f + 0.26f * over - 0.34f * pinched + creases + 0.05f * over * sinf(40 * off);
}

/* where the ends come out */
static void cut_knot(void) {
    MeshRing rings[KNOT_ROWS];
    Vec3 points[KNOT_ROWS * KNOT_COLS];
    for (int32_t row = 0; row < KNOT_ROWS; row++) {
        const float turn = PI_F * (float)row / (KNOT_ROWS - 1);
        const float wide = fmaxf(powf(fmaxf(sinf(turn), 0), 0.7f), 0.01f);
        const Vec3 at = vec3_add(KNOT_M, (Vec3){ 0, -0.034f * cosf(turn), 0.004f * cosf(turn) });
        rings[row] = shape_ring(at, (Vec3){ 0, 1, 0 }, (Vec3){ 0, 0, 1 },
                                (Vec2){ 0.026f * wide, 0.021f * wide });
    }
    mesh_net_round(rings, KNOT_ROWS, KNOT_COLS, points);
    for (int32_t i = 0; i < KNOT_ROWS * KNOT_COLS; i++) {
        const Vec3 middle = rings[i / KNOT_COLS].middle;
        const float full = knot_full((float)(i / KNOT_COLS) / (KNOT_ROWS - 1),
                                     TAU_F * (float)(i % KNOT_COLS) / KNOT_COLS);
        points[i] = vec3_lerp(middle, points[i], full);
    }
    const FormCut cut = { KNOT_COLS, KNOT_ROWS, true, STUFF_SCARF };
    form_cut(&cut, points);
}
