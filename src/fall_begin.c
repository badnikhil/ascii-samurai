/* fall_begin: the body that falls: weights at the joints, bones and limits as ropes between them,
 * and what gives first. */
#include <assert.h>
#include <string.h>

#include "fall_parts.h"
#include "hash.h"

#define STANDS_M 0.03f      /* a foot so near to the ground stands on it */
#define TURNS_MPS 0.8f      /* a shoulder, at most */
#define KNEE_MPS 0.9f       /* so fast the knee that gives goes forward */
#define GIVES_LATER_S 0.20f /* the other leg, at most */
#define BACK_HOLDS_S 0.38f
#define SEED_SALT 0xfa11u
/* hurled: of the speed of his trunk his knees and elbows have so much, his hands and feet */
#define NEAR_GOES 0.45f
#define FAR_GOES 0.0f
#define LIMB_GOES_MORE 0.40f

/* how thick he is at a joint, and the share of him that hangs there; shares by the segments of
 * Winter (as in skeleton.c), laid on their ends */
const float FALL_RADIUS_M[JOINT_COUNT] = {
    [JOINT_PELVIS] = 0.115f,    [JOINT_WAIST] = 0.110f,     [JOINT_NECK] = 0.075f,
    [JOINT_HEAD] = 0.100f,      [JOINT_SHOULDER] = 0.080f,  [JOINT_SHOULDER + 1] = 0.080f,
    [JOINT_ELBOW] = 0.046f,     [JOINT_ELBOW + 1] = 0.046f, [JOINT_WRIST] = 0.032f,
    [JOINT_WRIST + 1] = 0.032f, [JOINT_HAND] = 0.016f,      [JOINT_HAND + 1] = 0.016f,
    [JOINT_HIP] = 0.110f,       [JOINT_HIP + 1] = 0.110f,   [JOINT_KNEE] = 0.062f,
    [JOINT_KNEE + 1] = 0.062f,  [JOINT_ANKLE] = 0.045f,     [JOINT_ANKLE + 1] = 0.045f,
    [JOINT_BALL] = 0.004f,      [JOINT_BALL + 1] = 0.004f,  [JOINT_TOE] = 0.004f,
    [JOINT_TOE + 1] = 0.004f,
};
const float FALL_WEIGHT[JOINT_COUNT] = {
    [JOINT_PELVIS] = 0.10f,     [JOINT_WAIST] = 0.16f,      [JOINT_NECK] = 0.08f,
    [JOINT_HEAD] = 0.08f,       [JOINT_SHOULDER] = 0.07f,   [JOINT_SHOULDER + 1] = 0.07f,
    [JOINT_ELBOW] = 0.024f,     [JOINT_ELBOW + 1] = 0.024f, [JOINT_WRIST] = 0.012f,
    [JOINT_WRIST + 1] = 0.012f, [JOINT_HAND] = 0.006f,      [JOINT_HAND + 1] = 0.006f,
    [JOINT_HIP] = 0.095f,       [JOINT_HIP + 1] = 0.095f,   [JOINT_KNEE] = 0.06f,
    [JOINT_KNEE + 1] = 0.06f,   [JOINT_ANKLE] = 0.02f,      [JOINT_ANKLE + 1] = 0.02f,
    [JOINT_BALL] = 0.008f,      [JOINT_BALL + 1] = 0.008f,  [JOINT_TOE] = 0.006f,
    [JOINT_TOE + 1] = 0.006f,
};

static float goes_with_trunk(Joint joint, uint32_t seed);
static Vec3 turn_of(const Vec3 *at, const Vec3 *mps);
static Vec3 middle_of(const Vec3 *at);
static void trunk_goes(Fall *fall, Vec3 push_mps);
static void keep_head(Fall *fall, const BodyAxes *now);
static void keep_limbs(Fall *fall);
static void give_way(Fall *fall, uint32_t seed);
static void tie(Fall *fall, int32_t a, int32_t b, Vec2 limits_m);
static void tie_bones(Fall *fall);
static void tie_reach(Fall *fall, const Skeleton *now);
static void tie_foot(Fall *fall, const Vec3 *j, int32_t side);

void fall_begin(Fall *fall, const Skeleton *now, Vec3 push_mps, const BodyBuild *build,
                uint32_t seed) {
    memset(fall, 0, sizeof *fall);
    fall->build = *build;
    fall->origin = (Vec2){ now->joint[JOINT_PELVIS].x, now->joint[JOINT_PELVIS].y };
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        fall->at[i] = fall_from_origin(fall, now->joint[i]);
    }
    trunk_goes(fall, push_mps);
    keep_head(fall, &now->head);
    tie_bones(fall);
    tie_reach(fall, now);
    keep_limbs(fall);
    give_way(fall, seed);
}

void fall_keeps_speed(Fall *fall, const Vec3 mps[JOINT_COUNT]) {
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        fall->was[i] = vec3_sub(fall->was[i], vec3_scale(mps[i], FALL_DT_S));
    }
}

void fall_throw(Fall *fall, const Skeleton *now, Vec3 mps, Vec3 radps, const BodyBuild *build,
                uint32_t seed) {
    fall_begin(fall, now, mps, build, seed);
    fall->is_thrown = fall->flies = true;
    const Vec3 middle = middle_of(fall->at);
    Vec3 goes[JOINT_COUNT], lacks[JOINT_COUNT]; /* m/s; against a body that is stiff */
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        const Vec3 off = vec3_sub(fall->at[i], middle);
        const Vec3 stiff = vec3_add(mps, vec3_cross(radps, off));
        goes[i] = vec3_scale(stiff, goes_with_trunk((Joint)i, seed));
        lacks[i] = vec3_sub(stiff, goes[i]);
    }
    /* what they lack the whole of him gets: he flies and turns as he was hurled */
    const Vec3 more_mps = middle_of(lacks), more_radps = turn_of(fall->at, lacks);
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        const Vec3 turns = vec3_cross(more_radps, vec3_sub(fall->at[i], middle));
        const Vec3 is = vec3_add(goes[i], vec3_add(more_mps, turns));
        fall->was[i] = vec3_sub(fall->at[i], vec3_scale(is, FALL_DT_S));
    }
    for (int32_t i = 0; i < fall->rope_count; i++) { /* nothing holds him up */
        fall->rope[i].holds_s = fminf(fall->rope[i].holds_s, FALL_DT_S);
    }
}

/* It takes him at the trunk: what hangs on that is dragged after it, the outer the later, and one
 * arm and one leg looser than the other. */
static float goes_with_trunk(Joint joint, uint32_t seed) {
    if (joint < JOINT_ELBOW || joint == JOINT_HIP || joint == JOINT_HIP + 1) {
        return 1;
    }
    const bool is_arm = joint < JOINT_HIP;
    const int32_t side = (joint - JOINT_ELBOW) % SIDE_COUNT;
    const float loose = hash_unit((int32_t)seed, is_arm ? 3 : 4, SEED_SALT);
    const float mine = side == SIDE_LEFT ? loose : 1 - loose;
    const bool is_near = joint < JOINT_WRIST || joint == JOINT_KNEE || joint == JOINT_KNEE + 1;
    return (is_near ? NEAR_GOES : FAR_GOES) + LIMB_GOES_MORE * mine;
}

/* how fast weights at `at` that go with `mps` turn about their middle, all together, rad/s */
static Vec3 turn_of(const Vec3 *at, const Vec3 *mps) {
    const Vec3 middle = middle_of(at);
    Vec3 spin = { 0, 0, 0 };
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        const Vec3 off = vec3_sub(at[i], middle);
        spin = vec3_add(spin, vec3_scale(vec3_cross(off, mps[i]), FALL_WEIGHT[i]));
    }
    const float all = vec3_len(spin);
    if (all < 1e-6f) {
        return spin;
    }
    const Vec3 axis = vec3_scale(spin, 1 / all);
    float heavy = 0; /* about that axis */
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        const float arm_m = vec3_len(vec3_cross(axis, vec3_sub(at[i], middle)));
        heavy += FALL_WEIGHT[i] * arm_m * arm_m;
    }
    return vec3_scale(axis, all / heavy);
}

static Vec3 middle_of(const Vec3 *at) {
    Vec3 sum = { 0, 0, 0 };
    float whole = 0;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        sum = vec3_add(sum, vec3_scale(at[i], FALL_WEIGHT[i]));
        whole += FALL_WEIGHT[i];
    }
    return vec3_scale(sum, 1 / whole);
}

/* with that speed; feet that stand on the ground do not */
static void trunk_goes(Fall *fall, Vec3 push_mps) {
    float lowest_m = fall->at[0].z;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        lowest_m = fminf(lowest_m, fall->at[i].z);
    }
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        const bool stands =
            i >= JOINT_ANKLE &&
            fall->at[i].z - lowest_m < STANDS_M + (i < JOINT_BALL ? fall->build.ankle_m : 0);
        const float share = stands ? 0 : i >= JOINT_KNEE ? 0.5f : 1;
        fall->was[i] = vec3_sub(fall->at[i], vec3_scale(push_mps, share * FALL_DT_S));
    }
}

/* as it is, in the axes of the chest */
static void keep_head(Fall *fall, const BodyAxes *now) {
    const BodyAxes chest = fall_chest_of(fall->at);
    const Vec3 *way[3] = { &now->fwd, &now->left, &now->up };
    Vec3 *out[3] = { &fall->head.fwd, &fall->head.left, &fall->head.up };
    for (int32_t i = 0; i < 3; i++) {
        *out[i] = (Vec3){ vec3_dot(*way[i], chest.fwd), vec3_dot(*way[i], chest.left),
                          vec3_dot(*way[i], chest.up) };
    }
}

/* the way his knees bend, and how near his arms may come to the trunk */
static void keep_limbs(Fall *fall) {
    const BodyAxes hips = fall_hips_of(fall->at);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 hip = fall->at[JOINT_HIP + side];
        const Vec3 leg = vec3_sub(fall->at[JOINT_ANKLE + side], hip);
        const Vec3 knee = vec3_sub(fall->at[JOINT_KNEE + side], hip);
        const Vec3 bent = vec3_sub(knee, vec3_scale(leg, vec3_dot(knee, leg) / vec3_dot(leg, leg)));
        fall->knee_front[side] = vec3_add(vec3_scale(bent, 10), vec3_scale(hips.fwd, 0.1f));
    }
    for (int32_t i = JOINT_ELBOW; i < JOINT_HIP; i++) {
        fall->off_trunk_m[i - JOINT_ELBOW] =
            fminf(vec3_len(fall_off_trunk(fall, i)), TRUNK_M + FALL_RADIUS_M[i]);
    }
}

/* which leg gives first, how much later the other one does, and to which side his breast turns */
static void give_way(Fall *fall, uint32_t seed) {
    const BodyAxes chest = fall_chest_of(fall->at), hips = fall_hips_of(fall->at);
    const int32_t first = hash_unit((int32_t)seed, 0, SEED_SALT) < 0.5f ? SIDE_LEFT : SIDE_RIGHT;
    const float later_s = GIVES_LATER_S * (0.25f + 0.75f * hash_unit((int32_t)seed, 1, SEED_SALT));
    const int32_t knee = JOINT_KNEE + first, other = 1 - first;
    fall->was[knee] = vec3_sub(fall->was[knee], vec3_scale(hips.fwd, KNEE_MPS * FALL_DT_S));
    const float turns_mps = TURNS_MPS * (2 * hash_unit((int32_t)seed, 2, SEED_SALT) - 1);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        fall->was[JOINT_SHOULDER + side] =
            vec3_sub(fall->was[JOINT_SHOULDER + side],
                     vec3_scale(chest.fwd, side_sign(side) * turns_mps * FALL_DT_S));
    }
    const float leg_m =
        vec3_len(vec3_sub(fall->at[JOINT_HIP + other], fall->at[JOINT_ANKLE + other]));
    tie(fall, JOINT_HIP + other, JOINT_ANKLE + other, (Vec2){ 0.985f * leg_m, 9 });
    fall->rope[fall->rope_count - 1].holds_s = later_s;
}

/* A limit that the pose already breaks gives way to it, or it would throw the limb. */
static void tie(Fall *fall, int32_t a, int32_t b, Vec2 limits_m) {
    assert(fall->rope_count < FALL_ROPES_MAX);
    if (limits_m.x < limits_m.y) {
        const float now_m = vec3_len(vec3_sub(fall->at[a], fall->at[b]));
        limits_m = (Vec2){ fminf(limits_m.x, now_m), fmaxf(limits_m.y, now_m) };
    }
    fall->rope[fall->rope_count++] =
        (FallRope){ (uint8_t)a, (uint8_t)b, limits_m.x, limits_m.y, 0 };
}

static void tie_bones(Fall *fall) {
    const BodyBuild *b = &fall->build;
    const float half_m = b->half_hips_m, over_m = b->shoulder_over_neck_m;
    const float to_hip_m = sqrtf(b->to_waist_m * b->to_waist_m + half_m * half_m);
    const float broad_m = b->half_shoulders_m, chest_m = b->to_neck_m + over_m;
    const float to_shoulder_m = sqrtf(chest_m * chest_m + broad_m * broad_m);
    const float beside_m = sqrtf(over_m * over_m + broad_m * broad_m);
    const struct {
        int32_t a, b;
        float long_m;
        bool twice;
    } BONE[] = {
        { JOINT_HIP, JOINT_HIP + 1, 2 * half_m, false },
        { JOINT_PELVIS, JOINT_HIP, half_m, true },
        { JOINT_PELVIS, JOINT_WAIST, b->to_waist_m, false },
        { JOINT_WAIST, JOINT_HIP, to_hip_m, true },
        { JOINT_WAIST, JOINT_NECK, b->to_neck_m, false },
        { JOINT_WAIST, JOINT_SHOULDER, to_shoulder_m, true },
        { JOINT_NECK, JOINT_SHOULDER, beside_m, true },
        { JOINT_SHOULDER, JOINT_SHOULDER + 1, 2 * broad_m, false },
        { JOINT_NECK, JOINT_HEAD, b->to_head_m, false },
        { JOINT_SHOULDER, JOINT_ELBOW, b->upper_arm_m, true },
        { JOINT_ELBOW, JOINT_WRIST, b->forearm_m, true },
        { JOINT_WRIST, JOINT_HAND, b->hand_m, true },
        { JOINT_HIP, JOINT_KNEE, b->thigh_m, true },
        { JOINT_KNEE, JOINT_ANKLE, b->shank_m, true },
    };
    for (int32_t i = 0; i < (int32_t)(sizeof BONE / sizeof BONE[0]); i++) {
        for (int32_t side = 0; side < (BONE[i].twice ? SIDE_COUNT : 1); side++) {
            const int32_t a = BONE[i].a + (BONE[i].a >= JOINT_SHOULDER ? side : 0);
            tie(fall, a, BONE[i].b + side, (Vec2){ BONE[i].long_m, BONE[i].long_m });
        }
    }
}

/* What is no bone: how far joints bend. */
static void tie_reach(Fall *fall, const Skeleton *now) {
    const BodyBuild *b = &fall->build;
    const float side_m = b->to_waist_m + b->to_neck_m + b->shoulder_over_neck_m;
    const float leg_m = b->thigh_m + b->shank_m, arm_m = b->upper_arm_m + b->forearm_m;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const int32_t ankle = JOINT_ANKLE + side, ball = JOINT_BALL + side;
        tie_foot(fall, now->joint, side);
        tie(fall, JOINT_KNEE + side, ball, (Vec2){ 0.80f * b->shank_m, 1.14f * b->shank_m });
        tie(fall, JOINT_HIP + side, ankle, (Vec2){ 0.36f * leg_m, 0.995f * leg_m });
        tie(fall, JOINT_SHOULDER + side, JOINT_WRIST + side,
            (Vec2){ 0.38f * arm_m, 0.985f * arm_m });
        tie(fall, JOINT_ELBOW + side, JOINT_HAND + side,
            (Vec2){ 0.82f * (b->forearm_m + b->hand_m), b->forearm_m + b->hand_m });
        /* The trunk bends to a side and turns against the hips only so far. With half breadths p
         * and q and turned by t, hip and shoulder of a side are sqrt(h h + p p + q q - 2 p q cos t)
         * apart: 1.035 h at 70 degrees, 1.10 h at half a turn. */
        tie(fall, JOINT_HIP + side, JOINT_SHOULDER + side,
            (Vec2){ 0.78f * side_m, 1.035f * side_m });
        tie(fall, JOINT_HIP + side, JOINT_SHOULDER + 1 - side,
            (Vec2){ 0.84f * side_m, 1.16f * side_m });
        tie(fall, JOINT_HEAD, JOINT_SHOULDER + side,
            (Vec2){ 0.80f * b->half_shoulders_m, 1.45f * b->half_shoulders_m });
    }
    tie(fall, JOINT_PELVIS, JOINT_NECK,
        (Vec2){ 0.92f * (b->to_waist_m + b->to_neck_m), b->to_waist_m + b->to_neck_m });
    /* and at first his back still holds */
    const float back_m = vec3_len(vec3_sub(now->joint[JOINT_PELVIS], now->joint[JOINT_NECK]));
    tie(fall, JOINT_PELVIS, JOINT_NECK, (Vec2){ 0.985f * back_m, 9 });
    fall->rope[fall->rope_count - 1].holds_s = BACK_HOLDS_S;
    /* his head does not go under his breast */
    const float head_m = b->to_neck_m + b->to_head_m;
    tie(fall, JOINT_WAIST, JOINT_HEAD, (Vec2){ 0.93f * head_m, 1.01f * head_m });
    tie(fall, JOINT_KNEE, JOINT_KNEE + 1, (Vec2){ 0.15f, 9 });
    tie(fall, JOINT_ANKLE, JOINT_ANKLE + 1, (Vec2){ 0.12f, 9 });
}

/* as stiff as the pose has it */
static void tie_foot(Fall *fall, const Vec3 *j, int32_t side) {
    const int32_t ankle = JOINT_ANKLE + side, ball = JOINT_BALL + side, toe = JOINT_TOE + side;
    const float foot_m[3] = { vec3_len(vec3_sub(j[ankle], j[ball])),
                              vec3_len(vec3_sub(j[ball], j[toe])),
                              vec3_len(vec3_sub(j[ankle], j[toe])) };
    tie(fall, ankle, ball, (Vec2){ foot_m[0], foot_m[0] });
    tie(fall, ball, toe, (Vec2){ foot_m[1], foot_m[1] });
    tie(fall, ankle, toe, (Vec2){ foot_m[2], foot_m[2] });
}
