#include "hakama_cloth.h"

#include <string.h>

#include "cloth_body.h"
#include "hero_shape.h"

#define HAKAMA_LENGTH_M 0.90f
/* Half the width of the open hakama, forward and to the left, at the waist and at the hem. Folded
 * its pleats are HAKAMA_FOLD of that. */
#define HAKAMA_WAIST_FWD_M 0.086f
#define HAKAMA_WAIST_LEFT_M 0.114f
#define HAKAMA_HIPS_FWD_M 0.19f
#define HAKAMA_HIPS_LEFT_M 0.23f
#define HAKAMA_HEM_FWD_M 0.42f
#define HAKAMA_HEM_LEFT_M 0.42f
#define HAKAMA_TOP_M 0.170f /* above the hip joints */

/* How far the pleats keep the cloth off the middle of a leg: they are pressed and stand by
 * themselves, more so the wider the cloth is. This is what gives it the shape of an A. */
#define LEG_M (THIGH_M + SHANK_M)
#define HAKAMA_OFF_HIP_M 0.085f
#define HAKAMA_OFF_ANKLE_M 0.12f

#define RIDES_UP_M 0.12f
#define SLIDES_DOWN 0.03f    /* of the way in a substep: gone in a third of a second */
#define KNEE_BENDS_M 0.12f   /* so far above and below it the cloth feels it */
#define FOLD_COLS 0          /* to either side of the seam */
#define PUSHED_MOST_M 0.011f /* by the rules, in a substep */
#define FLARES_M 0.07f       /* outwards, at the hem */
#define LEG_ALONE_M 0.05f    /* the cloth goes no closer round it */
#define CROSSED_M 0.05f
/* so near it lies round a leg that lies at a horse, at the hip and at the hem */
#define ASTRIDE_HIP_M 0.115f
#define ASTRIDE_HEM_M 0.080f
#define SEWN_LOOSE_M 0.055f
#define DIVIDED_ROW 3 /* the crotch hangs low */
/* so far before and behind the middle between her legs the seam may lie, row by row */
static const float SEAM_OPEN_M[HAKAMA_ROWS] = { 1, 1, 1, 0.09f, 0.06f, 0.045f, 0.04f };

/* the A it is pressed into: half its width at the hips and at the hem, and from row to row */
#define PRESSED_HIPS_FWD_M 0.13f
#define PRESSED_HIPS_LEFT_M 0.16f
#define PRESSED_HEM_FWD_M 0.23f
#define PRESSED_HEM_LEFT_M 0.25f
#define PRESSED_ROW_M (0.888f / (HAKAMA_ROWS - 1))
#define PLEAT_SPRING_PER_S2 20.0f

/* Sitting on her heels: down from the waist every other column, the front first and on to her left
 * as far as the back, (forward, left, up) from her hip joints. In front the cloth goes over her
 * thighs and down before her knees, at the sides and behind it lies out on the floor. Laid by eye
 * beside pictures. */
#define SEATED_FLOOR_M (-0.245f)
#define RULES_LATE 6                /* they act in every substep: a little of them is much */
#define SEATED_SPRING_PER_S2 260.0f /* pulled smooth, and her legs lie on what is under them */
/* clang-format off */
#define SEATED_COLS 7
#define SEATED_ROWS 5
static const float SEATED[SEATED_COLS][SEATED_ROWS][3] = {
    { { 0.086f, 0, 0.170f }, { 0.175f, 0, 0.030f }, { 0.290f, 0, -0.055f },
      { 0.400f, 0, -0.125f }, { 0.460f, 0, SEATED_FLOOR_M } },
    { { 0.074f, 0.057f, 0.170f }, { 0.170f, 0.100f, 0.040f }, { 0.290f, 0.125f, -0.045f },
      { 0.405f, 0.140f, -0.115f }, { 0.465f, 0.150f, SEATED_FLOOR_M } },
    { { 0.043f, 0.099f, 0.170f }, { 0.110f, 0.185f, 0.045f }, { 0.200f, 0.235f, -0.060f },
      { 0.285f, 0.265f, -0.165f }, { 0.330f, 0.290f, SEATED_FLOOR_M } },
    { { 0, 0.114f, 0.170f }, { 0, 0.200f, 0.055f }, { 0.010f, 0.255f, -0.055f },
      { 0.020f, 0.310f, -0.160f }, { 0.030f, 0.360f, SEATED_FLOOR_M } },
    { { -0.043f, 0.099f, 0.170f }, { -0.090f, 0.175f, 0.055f }, { -0.140f, 0.225f, -0.055f },
      { -0.180f, 0.270f, -0.165f }, { -0.210f, 0.310f, SEATED_FLOOR_M } },
    { { -0.074f, 0.057f, 0.170f }, { -0.150f, 0.100f, 0.065f }, { -0.215f, 0.130f, -0.045f },
      { -0.270f, 0.155f, -0.165f }, { -0.310f, 0.180f, SEATED_FLOOR_M } },
    { { -0.086f, 0, 0.170f }, { -0.165f, 0, 0.070f }, { -0.235f, 0, -0.045f },
      { -0.285f, 0, -0.165f }, { -0.330f, 0, SEATED_FLOOR_M } },
};
/* clang-format on */

/* The way each column of the hakama looks, (forward, left): the first forward, then on to the left,
 * 15 degrees each. */
#define COS_15 0.965925826f
#define SIN_15 0.258819045f
#define COS_30 0.866025404f
#define COS_45 0.707106781f
static const Vec2 COLUMN_SIDES[HAKAMA_COLS] = {
    { 1, 0 },           { COS_15, SIN_15 },   { COS_30, 0.5f },   { COS_45, COS_45 },
    { 0.5f, COS_30 },   { SIN_15, COS_15 },   { 0, 1 },           { -SIN_15, COS_15 },
    { -0.5f, COS_30 },  { -COS_45, COS_45 },  { -COS_30, 0.5f },  { -COS_15, SIN_15 },
    { -1, 0 },          { -COS_15, -SIN_15 }, { -COS_30, -0.5f }, { -COS_45, -COS_45 },
    { -0.5f, -COS_30 }, { -SIN_15, -COS_15 }, { 0, -1 },          { SIN_15, -COS_15 },
    { 0.5f, -COS_30 },  { COS_45, -COS_45 },  { COS_30, -0.5f },  { COS_15, -SIN_15 },
};

/* The same where it is divided: each half goes round its leg from the seam in front, over the inner
 * side of the leg and its outer one, to the seam behind, 30 degrees a column. The seams have none.
 */
static const Vec2 TROUSER_SIDES[HAKAMA_COLS] = {
    { 0, 0 },           { 0.5f, -COS_30 },  { COS_30, -0.5f },  { 1, 0 },
    { COS_30, 0.5f },   { 0.5f, COS_30 },   { 0, 1 },           { -0.5f, COS_30 },
    { -COS_30, 0.5f },  { -1, 0 },          { -COS_30, -0.5f }, { -0.5f, -COS_30 },
    { 0, 0 },           { -0.5f, COS_30 },  { -COS_30, 0.5f },  { -1, 0 },
    { -COS_30, -0.5f }, { -0.5f, -COS_30 }, { 0, -1 },          { 0.5f, -COS_30 },
    { COS_30, -0.5f },  { 1, 0 },           { COS_30, 0.5f },   { 0.5f, COS_30 },
};

static void keep_pleats_in_order(HeroCloth *outfit, const BodyPose *pose);
static void keep_legs_inside(HeroCloth *outfit, const BodyPose *pose);
static void slide_down(Cloth *cloth, int32_t row, LimbRound leg);
static void hold_sewn(Cloth *cloth, int32_t row, const LimbRound *legs, const BodyAxes *pelvis);
static void hold_seam(Cloth *cloth, int32_t row, const LimbRound *legs, const BodyAxes *pelvis);
static LimbRound leg_at(const BodyPose *pose, int32_t side, float below_hip_m);

Vec3 hakama_cloth_open_place(int32_t col, int32_t row) {
    const Vec2 side = COLUMN_SIDES[col];
    const float down = (float)(row - 1) / (HAKAMA_ROWS - 2);
    const float row_m = HAKAMA_LENGTH_M / (HAKAMA_ROWS - 1);
    const float fwd_m =
        row == 0 ? HAKAMA_WAIST_FWD_M : lerpf(HAKAMA_HIPS_FWD_M, HAKAMA_HEM_FWD_M, down);
    const float left_m =
        row == 0 ? HAKAMA_WAIST_LEFT_M : lerpf(HAKAMA_HIPS_LEFT_M, HAKAMA_HEM_LEFT_M, down);
    return (Vec3){ fwd_m * side.x, left_m * side.y, HAKAMA_TOP_M - row_m * (float)row };
}

Vec3 hakama_cloth_seated_place(int32_t col, int32_t row) {
    const bool is_left = col <= HAKAMA_COLS / 2;
    const float round =
        (float)(is_left ? col : HAKAMA_COLS - col) * ((float)(SEATED_COLS - 1) / (HAKAMA_COLS / 2));
    const float down = (float)row * ((float)(SEATED_ROWS - 1) / (HAKAMA_ROWS - 1));
    const int32_t c = round < SEATED_COLS - 1 ? (int32_t)round : SEATED_COLS - 2;
    const int32_t r = down < SEATED_ROWS - 1 ? (int32_t)down : SEATED_ROWS - 2;
    float at[3];
    for (int32_t i = 0; i < 3; i++) {
        const float above = lerpf(SEATED[c][r][i], SEATED[c + 1][r][i], round - (float)c);
        const float below = lerpf(SEATED[c][r + 1][i], SEATED[c + 1][r + 1][i], round - (float)c);
        at[i] = lerpf(above, below, down - (float)r);
    }
    return (Vec3){ at[0], is_left ? at[1] : -at[1], at[2] };
}

void hakama_cloth_press_pleats(HeroCloth *outfit, const BodyPose *pose, float dt_s) {
    Cloth *cloth = &outfit->cloth;
    const int32_t first = cloth->pieces[OUTFIT_HAKAMA].first;
    const BodyAxes *axes = &pose->axes[TURNS_WITH_PELVIS];
    const Vec3 pelvis = vec3_sub(pose->joint[JOINT_PELVIS], outfit->origin);
    const float seated = hero_cloth_seated(outfit);
    const float pleats_per_s2 = PLEAT_SPRING_PER_S2 * (1 - outfit->astride); /* astride they lie open */
    const float spring_per_s2 = lerpf(pleats_per_s2, SEATED_SPRING_PER_S2, seated);
    for (int32_t i = HAKAMA_COLS; i < HAKAMA_COLS * HAKAMA_ROWS; i++) {
        const int32_t row = i / HAKAMA_COLS;
        const float down = (float)(row - 1) / (HAKAMA_ROWS - 2);
        const Vec2 side = COLUMN_SIDES[i % HAKAMA_COLS];
        const Vec3 a_shape = { side.x * lerpf(PRESSED_HIPS_FWD_M, PRESSED_HEM_FWD_M, down),
                               side.y * lerpf(PRESSED_HIPS_LEFT_M, PRESSED_HEM_LEFT_M, down),
                               HAKAMA_TOP_M - PRESSED_ROW_M * (float)row };
        const Vec3 pressed =
            seated > 0 ? vec3_lerp(a_shape, hakama_cloth_seated_place(i % HAKAMA_COLS, row), seated)
                       : a_shape;
        const Vec3 place = vec3_add(pelvis, body_axes_vector(axes, pressed));
        const Vec3 off = vec3_sub(place, cloth->pos[first + i]);
        cloth->vel_mps[first + i] =
            vec3_add(cloth->vel_mps[first + i], vec3_scale(off, spring_per_s2 * dt_s));
    }
}

void hakama_cloth_keep_in_order(HeroCloth *outfit, const BodyPose *pose) {
    const float seated = hero_cloth_seated(outfit);
    if (seated >= 1) {
        return;
    }
    const float share = powf(1 - seated, RULES_LATE);
    Vec3 was[HAKAMA_COLS * HAKAMA_ROWS];
    Vec3 *skirt = &outfit->cloth.pos[outfit->cloth.pieces[OUTFIT_HAKAMA].first];
    memcpy(was, skirt, sizeof was);
    keep_pleats_in_order(outfit, pose);
    keep_legs_inside(outfit, pose); /* the links have pulled the hakama over them */
    /* and between her legs no faster than cloth goes: where her feet uncross the fold flew round */
    for (int32_t i = 0; i < HAKAMA_COLS * HAKAMA_ROWS; i++) {
        const int32_t from_seam = (i + FOLD_COLS) % (HAKAMA_COLS / 2);
        const float most_m = from_seam <= 2 * FOLD_COLS ? PUSHED_MOST_M : INFINITY;
        const Vec3 pushed = vec3_sub(skirt[i], was[i]);
        const float slowed = fminf(most_m / fmaxf(vec3_len(pushed), 1e-6f), 1);
        skirt[i] = vec3_add(was[i], vec3_scale(pushed, slowed * share));
    }
}

/* Cloth does not go through cloth: no column of the hakama gets past the next one round her. Where
 * one did, it hung from the wrong side of its neighbour for as long as she stood. */
static void keep_pleats_in_order(HeroCloth *outfit, const BodyPose *pose) {
    Cloth *cloth = &outfit->cloth;
    const int32_t first = cloth->pieces[OUTFIT_HAKAMA].first;
    const BodyAxes *axes = &pose->axes[TURNS_WITH_PELVIS];
    for (int32_t i = HAKAMA_COLS; i < HAKAMA_COLS * HAKAMA_ROWS; i++) {
        const int32_t col = i % HAKAMA_COLS, next = (col + 1) % HAKAMA_COLS;
        const bool at_seam = col % (HAKAMA_COLS / 2) == 0 || next % (HAKAMA_COLS / 2) == 0;
        if (at_seam && i / HAKAMA_COLS >= DIVIDED_ROW) {
            continue; /* it goes ahead there, into the other leg's half */
        }
        const Vec2 on = vec2_norm(vec2_sub(COLUMN_SIDES[next], COLUMN_SIDES[col]));
        const Vec3 way = body_axes_vector(axes, (Vec3){ on.x, on.y, 0 });
        Vec3 *here = &cloth->pos[first + i], *there = &cloth->pos[first + i - col + next];
        const float past_m = -vec3_dot(vec3_sub(*there, *here), way);
        if (past_m > 0) {
            *here = vec3_sub(*here, vec3_scale(way, past_m / 2));
            *there = vec3_add(*there, vec3_scale(way, past_m / 2));
        }
    }
}

/* A hakama is divided like trousers: each half of a row stays round its own leg, at the place that
 * it reaches when she stands, and its middle in front and behind is the seam that runs between
 * them. So no leg can step out of it and it never gets into a tangle. */
static void keep_legs_inside(HeroCloth *outfit, const BodyPose *pose) {
    Cloth *cloth = &outfit->cloth;
    const ClothPiece *hakama = &cloth->pieces[OUTFIT_HAKAMA];
    const BodyAxes *pelvis = &pose->axes[TURNS_WITH_PELVIS];
    for (int32_t row = 1; row < HAKAMA_ROWS; row++) {
        const float below_hip_m = HAKAMA_LENGTH_M * (float)row / (HAKAMA_ROWS - 1) - HAKAMA_TOP_M;
        LimbRound legs[SIDE_COUNT];
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            legs[side] = leg_at(pose, side, below_hip_m);
            legs[side].middle = vec3_sub(legs[side].middle, outfit->origin);
            const float astride_m = lerpf(ASTRIDE_HIP_M, ASTRIDE_HEM_M, (float)row / (HAKAMA_ROWS - 1));
            legs[side].radius_m = lerpf(legs[side].radius_m, astride_m, outfit->astride);
        }
        const float half_gap_m = vec3_len(vec3_sub(legs[0].middle, legs[1].middle)) / 2;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            LimbRound *leg = &legs[side];
            if (row >= DIVIDED_ROW) {
                const float inside_m = clampf(half_gap_m, LEG_ALONE_M, leg->radius_m);
                leg->thinner.y = (side == SIDE_LEFT ? -1 : 1) * (leg->radius_m - inside_m);
                leg->broader.y =
                    (side == SIDE_LEFT ? 1 : -1) * FLARES_M * (1 - outfit->astride) * (float)row / (HAKAMA_ROWS - 1);
                leg->sides = TROUSER_SIDES;
                leg->first_col = side == SIDE_LEFT ? 1 : HAKAMA_COLS / 2 + 1;
                leg->end_col = leg->first_col + HAKAMA_COLS / 2 - 1;
            }
            cloth_keep_round(cloth, hakama, row, *leg);
            if (row >= DIVIDED_ROW) {
                slide_down(cloth, row, *leg);
            }
        }
        if (row >= DIVIDED_ROW) {
            hold_seam(cloth, row, legs, pelvis);
        } else {
            hold_sewn(cloth, row, legs, pelvis);
        }
    }
}

/* A leap folds the hem up behind a leg, and there it would hang for good. What lies far above its
 * place on the leg slides down it again. */
static void slide_down(Cloth *cloth, int32_t row, LimbRound leg) {
    Vec3 *nodes = &cloth->pos[cloth->pieces[OUTFIT_HAKAMA].first + row * HAKAMA_COLS];
    const Vec3 up = vec3_cross(leg.fwd, leg.left);
    for (int32_t col = leg.first_col; col < leg.end_col; col++) {
        const float above_m = vec3_dot(vec3_sub(nodes[col], leg.middle), up) - RIDES_UP_M;
        nodes[col] = vec3_sub(nodes[col], vec3_scale(up, SLIDES_DOWN * fmaxf(above_m, 0)));
    }
}

/* Under the waist the pleats are sewn down: no slack stands off her hips when a leg goes back. */
static void hold_sewn(Cloth *cloth, int32_t row, const LimbRound *legs, const BodyAxes *pelvis) {
    Vec3 *nodes = &cloth->pos[cloth->pieces[OUTFIT_HAKAMA].first + row * HAKAMA_COLS];
    for (int32_t col = 0; col < HAKAMA_COLS; col++) {
        const Vec2 side = COLUMN_SIDES[col];
        const Vec3 out =
            vec3_add(vec3_scale(pelvis->fwd, side.x), vec3_scale(pelvis->left, side.y));
        const float hips_m = fmaxf(vec3_dot(legs[0].middle, out), vec3_dot(legs[1].middle, out));
        const float off_m = vec3_dot(nodes[col], out) - hips_m - legs[0].radius_m - SEWN_LOOSE_M;
        nodes[col] = vec3_sub(nodes[col], vec3_scale(out, fmaxf(off_m, 0)));
    }
}

/* The middle of a row in front and behind: between her legs, the lower the closer together. Where
 * her feet cross, the fold between them closes, or one leg would be on the wrong side of it. */
static void hold_seam(Cloth *cloth, int32_t row, const LimbRound *legs, const BodyAxes *pelvis) {
    Vec3 *nodes = &cloth->pos[cloth->pieces[OUTFIT_HAKAMA].first + row * HAKAMA_COLS];
    const Vec3 between = vec3_lerp(legs[0].middle, legs[1].middle, 0.5f);
    const Vec3 apart = vec3_sub(legs[SIDE_LEFT].middle, legs[SIDE_RIGHT].middle);
    const float crossed = shape_smooth(CROSSED_M, 0, vec3_dot(apart, pelvis->left)) *
                          shape_smooth(0.35f, 0.2f, fabsf(vec3_dot(apart, pelvis->fwd)));
    const float least_m = crossed * (legs[0].radius_m + 0.02f);
    for (int32_t i = 0; i < 2; i++) {
        Vec3 *node = &nodes[i * HAKAMA_COLS / 2];
        const Vec3 out = vec3_scale(pelvis->fwd, i == 0 ? 1 : -1);
        const float off_m = vec3_dot(vec3_sub(*node, between), out);
        const float to_m = clampf(off_m, least_m, fmaxf(SEAM_OPEN_M[row], least_m));
        *node = vec3_add(*node, vec3_scale(out, to_m - off_m));
    }
}

static LimbRound leg_at(const BodyPose *pose, int32_t side, float below_hip_m) {
    const Vec3 hip = pose->joint[JOINT_HIP + side], knee = pose->joint[JOINT_KNEE + side];
    const Vec3 ankle = pose->joint[JOINT_ANKLE + side];
    const float below_knee_m = below_hip_m - THIGH_M;
    LimbRound leg = { .sides = COLUMN_SIDES,
                      .end_col = HAKAMA_COLS,
                      .radius_m =
                          lerpf(HAKAMA_OFF_HIP_M, HAKAMA_OFF_ANKLE_M, below_hip_m / LEG_M) };
    leg.middle = below_knee_m < 0 ? vec3_lerp(hip, knee, below_hip_m / THIGH_M)
                                  : vec3_lerp(knee, ankle, below_knee_m / SHANK_M);
    /* At the knee between the two bones: behind a shin alone is also on top of a bent thigh, and
     * there the back of the skirt hung after a leap. */
    const Vec3 thigh = vec3_norm(vec3_sub(hip, knee)), shin = vec3_norm(vec3_sub(knee, ankle));
    const Vec3 up =
        vec3_norm(vec3_lerp(thigh, shin, shape_smooth(-KNEE_BENDS_M, KNEE_BENDS_M, below_knee_m)));
    const Vec3 left = pose->axes[TURNS_WITH_PELVIS].left;
    leg.left = vec3_norm(vec3_sub(left, vec3_scale(up, vec3_dot(left, up))));
    leg.fwd = vec3_cross(leg.left, up);
    return leg;
}
