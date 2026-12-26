#include "hakama_cloth.h"

#include <string.h>

#include "cloth_body.h"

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
#define HAKAMA_SLACK_M 0.22f /* on the side of the other leg it hangs back between the two */
#define HAKAMA_SAG_M 0.08f   /* in front and behind it sags so far in beside a leg that steps */
#define HAKAMA_OFF_HIP_M 0.085f
#define HAKAMA_OFF_ANKLE_M 0.075f

/* the A it is pressed into: half its width at the hips and at the hem, and from row to row */
#define PRESSED_HIPS_FWD_M 0.13f
#define PRESSED_HIPS_LEFT_M 0.16f
#define PRESSED_HEM_FWD_M 0.23f
#define PRESSED_HEM_LEFT_M 0.25f
#define PRESSED_ROW_M (0.888f / (HAKAMA_ROWS - 1))
#define PLEAT_SPRING_PER_S2 12.0f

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

static void keep_pleats_in_order(HeroCloth *outfit, const BodyPose *pose);
static void keep_legs_inside(HeroCloth *outfit, const BodyPose *pose);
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
    const float spring_per_s2 = lerpf(PLEAT_SPRING_PER_S2, SEATED_SPRING_PER_S2, seated);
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
    for (int32_t i = 0; i < HAKAMA_COLS * HAKAMA_ROWS && seated > 0; i++) {
        skirt[i] = vec3_lerp(was[i], skirt[i], share);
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

/* A row stays round the places on her legs that it reaches when she stands: every column outside
 * both legs, as the hull of the two. So no leg can step out of it and it never gets into a
 * tangle. */
static void keep_legs_inside(HeroCloth *outfit, const BodyPose *pose) {
    const ClothPiece *hakama = &outfit->cloth.pieces[OUTFIT_HAKAMA];
    for (int32_t row = 1; row < HAKAMA_ROWS; row++) {
        const float below_hip_m = HAKAMA_LENGTH_M * (float)row / (HAKAMA_ROWS - 1) - HAKAMA_TOP_M;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            LimbRound leg = leg_at(pose, side, below_hip_m);
            leg.middle = vec3_sub(leg.middle, outfit->origin);
            leg.slack = vec2_scale((Vec2){ 0, side == SIDE_LEFT ? -1 : 1 }, HAKAMA_SLACK_M);
            leg.slack_ahead_m = HAKAMA_SAG_M;
            cloth_keep_round(&outfit->cloth, hakama, row, leg);
        }
    }
}

static LimbRound leg_at(const BodyPose *pose, int32_t side, float below_hip_m) {
    const Vec3 hip = pose->joint[JOINT_HIP + side], knee = pose->joint[JOINT_KNEE + side];
    const Vec3 ankle = pose->joint[JOINT_ANKLE + side];
    const float below_knee_m = below_hip_m - THIGH_M;
    LimbRound leg = { .sides = COLUMN_SIDES,
                      .radius_m =
                          lerpf(HAKAMA_OFF_HIP_M, HAKAMA_OFF_ANKLE_M, below_hip_m / LEG_M) };
    Vec3 up;
    if (below_knee_m < 0) {
        leg.middle = vec3_lerp(hip, knee, below_hip_m / THIGH_M);
        up = vec3_norm(vec3_sub(hip, knee));
    } else {
        leg.middle = vec3_lerp(knee, ankle, below_knee_m / SHANK_M);
        up = vec3_norm(vec3_sub(knee, ankle));
    }
    const Vec3 left = pose->axes[TURNS_WITH_PELVIS].left;
    leg.left = vec3_norm(vec3_sub(left, vec3_scale(up, vec3_dot(left, up))));
    leg.fwd = vec3_cross(leg.left, up);
    return leg;
}
