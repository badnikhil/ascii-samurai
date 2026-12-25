#include "fall.h"

#include <assert.h>
#include <string.h>

#include "hash.h"
#include "hero_shape.h"
#include "physics_constants.h"
#include "rotation.h"

#define ROUNDS 6        /* over all ropes in a step */
#define STANDS_M 0.03f  /* a foot so near to the ground stands on it */
#define GRIP 0.75f      /* friction of cloth and skin on earth, about */
#define AIR_PER_S 0.25f /* what limbs lose of their speed: joints are not free of friction */
#define DOWN_PER_S 6.0f /* the same once the trunk lies */
#define PROPPED_S 1.5f
#define THROWN_FOR_S 0.15f
#define TRUNK_RISES_MPS 0.15f
#define LIMBS_RISE_MPS 0.8f
#define TURN_LEAST 0.35f
#define TURNS_MPS 0.8f /* a shoulder, at most */
#define KNEES_TURN_PER_S 6.0f
#define RISES_MPS 0.3f
#define KNEE_MPS 0.9f       /* so fast the knee that gives goes forward */
#define GIVES_LATER_S 0.20f /* the other leg, at most */
#define BACK_HOLDS_S 0.38f
#define CALMS_FROM_S 0.5f
#define CALMS_FOR_S 1.1f
#define STILL_MPS 0.035f
#define STILL_FOR_S 0.25f
#define LONGEST_S 6.0f   /* then he lies, whatever still slides */
#define FASTEST_MPS 7.0f /* of any joint: from standing height his head comes down with 5.4 */
#define THROWN_MPS 13.0f
#define SLIDES_FROM_MPS 0.5f /* slower than that he has come to rest */
#define SLIDES_GRIP 0.55f    /* on grass and earth, once he is in motion */
#define ROLLS 0.7f
#define REACHES_MPS2 45.0f
#define LED_PER_S 22.0f
#define TRUNK_M 0.115f
#define SEED_SALT 0xfa11u

/* how thick he is at a joint, and the share of him that hangs there; shares by the segments of
 * Winter (as in skeleton.c), laid on their ends */
static const float RADIUS_M[JOINT_COUNT] = {
    [JOINT_PELVIS] = 0.115f,    [JOINT_WAIST] = 0.110f,     [JOINT_NECK] = 0.075f,
    [JOINT_HEAD] = 0.100f,      [JOINT_SHOULDER] = 0.080f,  [JOINT_SHOULDER + 1] = 0.080f,
    [JOINT_ELBOW] = 0.046f,     [JOINT_ELBOW + 1] = 0.046f, [JOINT_WRIST] = 0.032f,
    [JOINT_WRIST + 1] = 0.032f, [JOINT_HAND] = 0.016f,      [JOINT_HAND + 1] = 0.016f,
    [JOINT_HIP] = 0.110f,       [JOINT_HIP + 1] = 0.110f,   [JOINT_KNEE] = 0.062f,
    [JOINT_KNEE + 1] = 0.062f,  [JOINT_ANKLE] = 0.045f,     [JOINT_ANKLE + 1] = 0.045f,
    [JOINT_BALL] = 0.004f,      [JOINT_BALL + 1] = 0.004f,  [JOINT_TOE] = 0.004f,
    [JOINT_TOE + 1] = 0.004f,
};
static const float WEIGHT[JOINT_COUNT] = {
    [JOINT_PELVIS] = 0.10f,     [JOINT_WAIST] = 0.16f,      [JOINT_NECK] = 0.08f,
    [JOINT_HEAD] = 0.08f,       [JOINT_SHOULDER] = 0.07f,   [JOINT_SHOULDER + 1] = 0.07f,
    [JOINT_ELBOW] = 0.024f,     [JOINT_ELBOW + 1] = 0.024f, [JOINT_WRIST] = 0.012f,
    [JOINT_WRIST + 1] = 0.012f, [JOINT_HAND] = 0.006f,      [JOINT_HAND + 1] = 0.006f,
    [JOINT_HIP] = 0.095f,       [JOINT_HIP + 1] = 0.095f,   [JOINT_KNEE] = 0.06f,
    [JOINT_KNEE + 1] = 0.06f,   [JOINT_ANKLE] = 0.02f,      [JOINT_ANKLE + 1] = 0.02f,
    [JOINT_BALL] = 0.008f,      [JOINT_BALL + 1] = 0.008f,  [JOINT_TOE] = 0.006f,
    [JOINT_TOE + 1] = 0.006f,
};

static Vec3 middle_of(const Vec3 *at);
static void reach_for_ground(Fall *fall, float ground_m);
static void tie_bones(Fall *fall);
static void tie_reach(Fall *fall, const Skeleton *now);
static void tie(Fall *fall, int32_t a, int32_t b, Vec2 limits_m);
static void small_step(Fall *fall, float ground_m);
static void keep_ropes(Fall *fall);
static void turn_knees(Fall *fall);
static void keep_knees_forward(Fall *fall);
static Vec3 off_trunk(const Fall *fall, int32_t joint);
static void keep_turn(Fall *fall);
static void keep_arms_out(Fall *fall);
static void keep_above(Fall *fall, float ground_m);
static bool lies_still(const Fall *fall, const Vec3 *began);
static void push_apart(Fall *fall, int32_t a, int32_t b, Vec3 by);
static void note_hits(Fall *fall, float ground_m);
static void show(const Fall *fall, Skeleton *body);
static BodyAxes axes_between(const Vec3 *at, Joint left_one, Vec3 up);
static BodyAxes hips_of(const Vec3 *at);

void fall_begin(Fall *fall, const Skeleton *now, Vec3 push_mps, const BodyBuild *build,
                uint32_t seed) {
    memset(fall, 0, sizeof *fall);
    fall->build = *build;
    memcpy(fall->at, now->joint, sizeof fall->at);
    float lowest_m = fall->at[0].z;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        lowest_m = fminf(lowest_m, fall->at[i].z);
    }
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        const bool stands =
            i >= JOINT_ANKLE &&
            fall->at[i].z - lowest_m < STANDS_M + (i < JOINT_BALL ? build->ankle_m : 0);
        const float share = stands ? 0 : i >= JOINT_KNEE ? 0.5f : 1;
        fall->was[i] = vec3_sub(fall->at[i], vec3_scale(push_mps, share * FALL_DT_S));
    }
    const BodyAxes chest = axes_between(fall->at, JOINT_SHOULDER,
                                        vec3_sub(fall->at[JOINT_NECK], fall->at[JOINT_WAIST]));
    const Vec3 *way[3] = { &now->head.fwd, &now->head.left, &now->head.up };
    Vec3 *out[3] = { &fall->head.fwd, &fall->head.left, &fall->head.up };
    for (int32_t i = 0; i < 3; i++) {
        *out[i] = (Vec3){ vec3_dot(*way[i], chest.fwd), vec3_dot(*way[i], chest.left),
                          vec3_dot(*way[i], chest.up) };
    }
    tie_bones(fall);
    tie_reach(fall, now);
    const BodyAxes hips = hips_of(fall->at);
    for (int32_t side = 0; side < SIDE_COUNT; side++) { /* they point where they are bent to */
        const Vec3 hip = fall->at[JOINT_HIP + side];
        const Vec3 leg = vec3_sub(fall->at[JOINT_ANKLE + side], hip);
        const Vec3 knee = vec3_sub(fall->at[JOINT_KNEE + side], hip);
        const Vec3 bent = vec3_sub(knee, vec3_scale(leg, vec3_dot(knee, leg) / vec3_dot(leg, leg)));
        fall->knee_front[side] = vec3_add(vec3_scale(bent, 10), vec3_scale(hips.fwd, 0.1f));
    }
    for (int32_t i = JOINT_ELBOW; i < JOINT_HIP; i++) {
        fall->off_trunk_m[i - JOINT_ELBOW] =
            fminf(vec3_len(off_trunk(fall, i)), TRUNK_M + RADIUS_M[i]);
    }
    /* which leg gives first, and how much later the other one does */
    const int32_t first = hash_unit((int32_t)seed, 0, SEED_SALT) < 0.5f ? SIDE_LEFT : SIDE_RIGHT;
    const float later_s = GIVES_LATER_S * (0.25f + 0.75f * hash_unit((int32_t)seed, 1, SEED_SALT));
    const int32_t knee = JOINT_KNEE + first, other = 1 - first;
    fall->was[knee] = vec3_sub(fall->was[knee], vec3_scale(hips.fwd, KNEE_MPS * FALL_DT_S));
    /* and to which side his breast turns */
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

void fall_throw(Fall *fall, const Skeleton *now, Vec3 mps, Vec3 radps, const BodyBuild *build,
                uint32_t seed) {
    fall_begin(fall, now, mps, build, seed);
    fall->is_thrown = fall->flies = true;
    const Vec3 middle = middle_of(fall->at);
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        const Vec3 turns_mps = vec3_cross(radps, vec3_sub(fall->at[i], middle));
        fall->was[i] = vec3_sub(fall->at[i], vec3_scale(vec3_add(mps, turns_mps), FALL_DT_S));
    }
    for (int32_t i = 0; i < fall->rope_count; i++) { /* nothing holds him up */
        fall->rope[i].holds_s = fminf(fall->rope[i].holds_s, FALL_DT_S);
    }
}

static Vec3 middle_of(const Vec3 *at) {
    Vec3 sum = { 0, 0, 0 };
    float whole = 0;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        sum = vec3_add(sum, vec3_scale(at[i], WEIGHT[i]));
        whole += WEIGHT[i];
    }
    return vec3_scale(sum, 1 / whole);
}

/* In the air his hands go down and out to where he will land, and he draws in his chin. */
static void reach_for_ground(Fall *fall, float ground_m) {
    const Vec3 *at = fall->at;
    const Vec3 chest = vec3_lerp(at[JOINT_WAIST], at[JOINT_NECK], 0.8f);
    const float near = clampf(1.6f - (chest.z - ground_m), 0.2f, 1);
    const Vec3 left = vec3_norm(vec3_sub(at[JOINT_SHOULDER], at[JOINT_SHOULDER + 1]));
    const Vec3 fwd = vec3_cross(left, vec3_norm(vec3_sub(at[JOINT_NECK], at[JOINT_WAIST])));
    const float push_m = near * REACHES_MPS2 * FALL_DT_S * FALL_DT_S;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        Vec3 to = vec3_add(at[JOINT_SHOULDER + side], vec3_scale(left, 0.30f * side_sign(side)));
        to.z -= 0.40f;
        const Vec3 way = vec3_sub(to, at[JOINT_WRIST + side]);
        const Vec3 by = vec3_scale(way, push_m / fmaxf(vec3_len(way), 0.2f));
        fall->at[JOINT_WRIST + side] = vec3_add(at[JOINT_WRIST + side], by);
        fall->at[JOINT_HAND + side] = vec3_add(at[JOINT_HAND + side], by);
    }
    fall->at[JOINT_HEAD] = vec3_add(at[JOINT_HEAD], vec3_scale(fwd, 0.6f * push_m));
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

/* What is no bone: how far joints bend. The feet are as stiff as the pose has them. */
static void tie_reach(Fall *fall, const Skeleton *now) {
    const BodyBuild *b = &fall->build;
    const float side_m = b->to_waist_m + b->to_neck_m + b->shoulder_over_neck_m;
    const float leg_m = b->thigh_m + b->shank_m, arm_m = b->upper_arm_m + b->forearm_m;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const int32_t ankle = JOINT_ANKLE + side, ball = JOINT_BALL + side, toe = JOINT_TOE + side;
        const Vec3 *j = now->joint;
        const float foot_m[3] = { vec3_len(vec3_sub(j[ankle], j[ball])),
                                  vec3_len(vec3_sub(j[ball], j[toe])),
                                  vec3_len(vec3_sub(j[ankle], j[toe])) };
        tie(fall, ankle, ball, (Vec2){ foot_m[0], foot_m[0] });
        tie(fall, ball, toe, (Vec2){ foot_m[1], foot_m[1] });
        tie(fall, ankle, toe, (Vec2){ foot_m[2], foot_m[2] });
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

void fall_step(Fall *fall, Skeleton *body, float ground_m, float dt_s) {
    skeleton_begin_step(body);
    fall->hit_mps = 0;
    if (fall->rests) {
        return;
    }
    fall->left_s += dt_s;
    while (fall->left_s > 0.5f * FALL_DT_S && !fall->rests) {
        small_step(fall, ground_m);
        fall->left_s -= FALL_DT_S;
    }
    show(fall, body);
}

void fall_lead(Fall *fall, const Vec3 to[JOINT_COUNT], float most_mps, Skeleton *body,
               float ground_m, float dt_s) {
    skeleton_begin_step(body);
    fall->left_s += dt_s;
    for (; fall->left_s > 0.5f * FALL_DT_S; fall->left_s -= FALL_DT_S) {
        for (int32_t i = 0; i < JOINT_COUNT; i++) {
            const Vec3 way = vec3_sub(to[i], fall->at[i]);
            const float far_m = fmaxf(vec3_len(way), 1e-6f);
            const float goes_m = fminf(LED_PER_S * far_m, most_mps) * FALL_DT_S;
            fall->was[i] = fall->at[i];
            fall->at[i] = vec3_add(fall->at[i], vec3_scale(way, goes_m / far_m));
        }
        turn_knees(fall);
        for (int32_t round = 0; round < ROUNDS; round++) {
            keep_knees_forward(fall);
            keep_ropes(fall);
            keep_above(fall, ground_m);
        }
        fall->age_s += FALL_DT_S;
    }
    show(fall, body);
}

static void small_step(Fall *fall, float ground_m) {
    for (int32_t i = 0; i < JOINT_COUNT && fall->age_s == 0; i++) {
        fall->under_m[i] = fmaxf(ground_m + RADIUS_M[i] - fall->at[i].z, 0);
        fall->touched[i] = fall->at[i].z < ground_m + 1.5f * RADIUS_M[i];
    }
    /* or propped up on a knee or an elbow, after so long */
    if (fall->is_thrown) {
        for (int32_t i = 0; i <= JOINT_SHOULDER + 1; i++) {
            fall->flies = fall->flies && fall->at[i].z > ground_m + 1.1f * RADIUS_M[i];
        }
        fall->landed_s += fall->flies ? 0 : FALL_DT_S;
        if (fall->flies) {
            reach_for_ground(fall, ground_m);
        }
    }
    const Vec3 slides = vec3_sub(fall->at[JOINT_WAIST], fall->was[JOINT_WAIST]);
    const float slides_mps = fall->is_thrown ? hypotf(slides.x, slides.y) / FALL_DT_S : 0;
    const float lies_s = fall->is_thrown ? fall->landed_s : fall->age_s;
    const bool is_down =
        !fall->flies && slides_mps < SLIDES_FROM_MPS &&
        (lies_s > PROPPED_S || (fall->at[JOINT_PELVIS].z - ground_m < 2 * TRUNK_M &&
                                fall->at[JOINT_NECK].z - ground_m < 2.5f * TRUNK_M));
    fall->down_s += is_down ? FALL_DT_S : 0;
    const float lost_per_s = is_down ? DOWN_PER_S * (1 + 4 * fall->down_s) : AIR_PER_S;
    const float keeps = 1 - lost_per_s * FALL_DT_S;
    const float weak = fall->fades_s > 0 ? shape_smooth(0, fall->fades_s, fall->age_s) : 1;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        Vec3 way = vec3_scale(vec3_sub(fall->at[i], fall->was[i]), keeps);
        way = vec3_scale(way, fminf(1, (fall->is_thrown ? THROWN_MPS : FASTEST_MPS) * FALL_DT_S /
                                           fmaxf(vec3_len(way), 1e-9f)));
        /* limp flesh does not spring up; a throw at the beginning may lift him */
        const bool is_trunk = i < JOINT_ELBOW || i == JOINT_HIP || i == JOINT_HIP + 1;
        /* one who still slides rolls over himself */
        const float rises_mps =
            fmaxf(is_trunk ? TRUNK_RISES_MPS : LIMBS_RISE_MPS, ROLLS * slides_mps);
        if (fall->age_s > THROWN_FOR_S && !fall->flies) {
            way.z = fminf(way.z, rises_mps * FALL_DT_S);
        }
        way.z = way.z > 0 ? weak * way.z : way.z; /* else a push would let him hover */
        fall->was[i] = fall->at[i];
        fall->at[i] = vec3_add(fall->at[i], way);
        /* what strength he has left bears him, but his feet stay on the ground */
        const float falls = i >= JOINT_ANKLE ? 1 : weak;
        fall->at[i].z -= falls * GRAVITY_MPS2 * FALL_DT_S * FALL_DT_S;
    }
    note_hits(fall, ground_m);
    Vec3 began[JOINT_COUNT];
    memcpy(began, fall->was, sizeof began);
    turn_knees(fall);
    for (int32_t round = 0; round < ROUNDS; round++) {
        keep_arms_out(fall);
        keep_knees_forward(fall);
        keep_turn(fall);
        keep_ropes(fall);
        keep_above(fall, ground_m);
    }
    fall->age_s += FALL_DT_S;
    /* once down, his last motion goes out of him, and with it the trembling of ropes that pull
     * against each other */
    const float calm = clampf((fall->down_s - CALMS_FROM_S) / CALMS_FOR_S, 0, 1);
    const float all = clampf((fall->down_s - CALMS_FROM_S) / CALMS_FOR_S - 1, 0, 1);
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        fall->at[i] = vec3_lerp(fall->at[i], began[i], calm * calm * (0.9f + 0.1f * all));
        fall->was[i] = vec3_lerp(fall->was[i], fall->at[i], calm * calm);
    }
    fall->still_s = is_down && lies_still(fall, began) ? fall->still_s + FALL_DT_S : 0;
    fall->rests = fall->still_s > STILL_FOR_S || lies_s > LONGEST_S;
}

/* each joint once: limp flesh does not bounce */
static void note_hits(Fall *fall, float ground_m) {
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        if (fall->touched[i] || fall->at[i].z > ground_m + RADIUS_M[i]) {
            continue;
        }
        fall->touched[i] = true;
        const float mps = WEIGHT[i] * (fall->was[i].z - fall->at[i].z) / FALL_DT_S;
        if (mps > fall->hit_mps) {
            fall->hit_mps = mps;
            fall->hit = (Vec3){ fall->at[i].x, fall->at[i].y, ground_m };
        }
    }
}

static void keep_ropes(Fall *fall) {
    for (int32_t i = 0; i < fall->rope_count; i++) {
        const FallRope *rope = &fall->rope[i];
        if (rope->holds_s > 0 && fall->age_s > rope->holds_s) {
            continue;
        }
        const Vec3 off = vec3_sub(fall->at[rope->b], fall->at[rope->a]);
        const float far_m = fmaxf(vec3_len(off), 1e-6f);
        const float want_m = clampf(far_m, rope->least_m, rope->most_m);
        push_apart(fall, rope->a, rope->b, vec3_scale(off, (want_m - far_m) / far_m));
    }
}

/* b goes by that much farther from a, the lighter one more */
static void push_apart(Fall *fall, int32_t a, int32_t b, Vec3 by) {
    const float share = WEIGHT[a] / (WEIGHT[a] + WEIGHT[b]);
    fall->at[b] = vec3_add(fall->at[b], vec3_scale(by, share));
    fall->at[a] = vec3_sub(fall->at[a], vec3_scale(by, 1 - share));
}

/* The way each knee points goes along with its leg, and as long as the leg hangs from the hips more
 * than it points back up at them, it comes round to where the hips face. */
static void turn_knees(Fall *fall) {
    const BodyAxes hips = hips_of(fall->at);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 leg =
            vec3_norm(vec3_sub(fall->at[JOINT_ANKLE + side], fall->at[JOINT_HIP + side]));
        const Vec3 rest = vec3_add(vec3_scale(hips.fwd, -vec3_dot(leg, hips.up)),
                                   vec3_scale(hips.up, vec3_dot(leg, hips.fwd)));
        Vec3 front =
            vec3_add(fall->knee_front[side], vec3_scale(rest, KNEES_TURN_PER_S * FALL_DT_S));
        front = vec3_sub(front, vec3_scale(leg, vec3_dot(front, leg)));
        fall->knee_front[side] = vec3_scale(front, 1 / fmaxf(vec3_len(front), 1e-4f));
    }
}

/* A knee lies on the front side of the line from hip to ankle. */
static void keep_knees_forward(Fall *fall) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 front = fall->knee_front[side];
        const float lacks_m =
            vec3_dot(vec3_sub(fall->at[JOINT_HIP + side], fall->at[JOINT_KNEE + side]), front);
        if (lacks_m > 0) { /* softly: the ropes have the last word */
            const Vec3 by = vec3_scale(front, 0.1f * lacks_m);
            push_apart(fall, JOINT_HIP + side, JOINT_KNEE + side, by);
            push_apart(fall, JOINT_ANKLE + side, JOINT_KNEE + side, by);
        }
    }
}

/* Hips and shoulders turned against each other by more than TURN_LEAST has the cosine of go back.
 */
static void keep_turn(Fall *fall) {
    Vec3 *at = fall->at;
    const Vec3 hips = vec3_norm(vec3_sub(at[JOINT_HIP], at[JOINT_HIP + 1]));
    const Vec3 shoulders = vec3_norm(vec3_sub(at[JOINT_SHOULDER], at[JOINT_SHOULDER + 1]));
    const float lacks = TURN_LEAST - vec3_dot(hips, shoulders);
    for (int32_t side = 0; side < SIDE_COUNT && lacks > 0; side++) {
        const float by_m = 0.03f * lacks * side_sign(side);
        at[JOINT_HIP + side] = vec3_add(at[JOINT_HIP + side], vec3_scale(shoulders, by_m));
        at[JOINT_SHOULDER + side] = vec3_add(at[JOINT_SHOULDER + side], vec3_scale(hips, by_m));
    }
}

/* from the trunk, a rod from the pelvis to the neck */
static Vec3 off_trunk(const Fall *fall, int32_t joint) {
    const Vec3 low = fall->at[JOINT_PELVIS], rod = vec3_sub(fall->at[JOINT_NECK], low);
    const Vec3 at = vec3_sub(fall->at[joint], low);
    return vec3_sub(at, vec3_scale(rod, clampf(vec3_dot(at, rod) / vec3_dot(rod, rod), 0, 1)));
}

/* elbows and hands stay out of it */
static void keep_arms_out(Fall *fall) {
    for (int32_t i = JOINT_ELBOW; i < JOINT_HIP; i++) {
        const Vec3 off = off_trunk(fall, i);
        const float far_m = fmaxf(vec3_len(off), 1e-4f);
        const float lacks_m = fall->off_trunk_m[i - JOINT_ELBOW] - far_m;
        if (lacks_m > 0) {
            push_apart(fall, JOINT_WAIST, i, vec3_scale(off, lacks_m / far_m));
        }
    }
}

static void keep_above(Fall *fall, float ground_m) {
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        /* what was in it at first comes out of it slowly */
        const float in_m = fmaxf(fall->under_m[i] - RISES_MPS * fall->age_s, 0);
        const float deep_m = ground_m + RADIUS_M[i] - in_m - fall->at[i].z;
        if (deep_m <= 0) {
            continue;
        }
        fall->at[i].z += deep_m;
        /* what pressed it down holds it back from sliding (Coulomb) */
        const Vec2 slid = { fall->at[i].x - fall->was[i].x, fall->at[i].y - fall->was[i].y };
        const float slid_m = vec2_len(slid),
                    back = fminf(
                        (fall->is_thrown ? SLIDES_GRIP : GRIP) * deep_m / fmaxf(slid_m, 1e-9f), 1);
        fall->at[i].x -= slid.x * back;
        fall->at[i].y -= slid.y * back;
        fall->was[i].z = fmaxf(fall->was[i].z, fall->at[i].z); /* no bouncing up again */
    }
}

static bool lies_still(const Fall *fall, const Vec3 *began) {
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        if (vec3_len(vec3_sub(fall->at[i], began[i])) > STILL_MPS * FALL_DT_S) {
            return false;
        }
    }
    return true;
}

static BodyAxes hips_of(const Vec3 *at) {
    return axes_between(at, JOINT_HIP, vec3_sub(at[JOINT_WAIST], at[JOINT_PELVIS]));
}

/* `left_one`: the left of a pair of joints that lie across the body */
static BodyAxes axes_between(const Vec3 *at, Joint left_one, Vec3 up) {
    return body_axes_from(vec3_sub(at[left_one], at[left_one + 1]), up);
}

/* The bones of the picture are exactly as long as he is, from the trunk outwards. */
static void show(const Fall *fall, Skeleton *body) {
    const BodyBuild *b = &fall->build;
    const Vec3 *at = fall->at;
    Vec3 *j = body->joint;
    body->pelvis = axes_between(at, JOINT_HIP, vec3_sub(at[JOINT_WAIST], at[JOINT_PELVIS]));
    body->chest = axes_between(at, JOINT_SHOULDER, vec3_sub(at[JOINT_NECK], at[JOINT_WAIST]));
    j[JOINT_PELVIS] = vec3_lerp(at[JOINT_HIP], at[JOINT_HIP + 1], 0.5f);
    j[JOINT_WAIST] = vec3_add(j[JOINT_PELVIS], vec3_scale(body->pelvis.up, b->to_waist_m));
    j[JOINT_NECK] = vec3_add(j[JOINT_WAIST], vec3_scale(body->chest.up, b->to_neck_m));
    const Vec3 to_head = vec3_norm(vec3_sub(at[JOINT_HEAD], at[JOINT_NECK]));
    j[JOINT_HEAD] = vec3_add(j[JOINT_NECK], vec3_scale(to_head, b->to_head_m));
    /* he looks where he looked, turned with the breast and with the neck */
    const Vec3 up = body_axes_vector(&body->chest, fall->head.up), axis = vec3_cross(up, to_head);
    const float sine = vec3_len(axis);
    const Vec3 turn = vec3_scale(axis, atan2f(sine, vec3_dot(up, to_head)) / fmaxf(sine, 1e-5f));
    body->head = body_axes_from(
        rotation_apply(turn, body_axes_vector(&body->chest, fall->head.left)), to_head);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float out = side_sign(side);
        const Vec3 shoulder = { 0, b->half_shoulders_m * out, b->shoulder_over_neck_m };
        j[JOINT_SHOULDER + side] =
            vec3_add(j[JOINT_NECK], body_axes_vector(&body->chest, shoulder));
        j[JOINT_HIP + side] =
            vec3_add(j[JOINT_PELVIS], vec3_scale(body->pelvis.left, b->half_hips_m * out));
        const struct {
            int32_t from, to;
            float long_m;
        } BONE[] = { { JOINT_SHOULDER, JOINT_ELBOW, b->upper_arm_m },
                     { JOINT_ELBOW, JOINT_WRIST, b->forearm_m },
                     { JOINT_WRIST, JOINT_HAND, b->hand_m },
                     { JOINT_HIP, JOINT_KNEE, b->thigh_m },
                     { JOINT_KNEE, JOINT_ANKLE, b->shank_m } };
        for (int32_t i = 0; i < 5; i++) {
            const Vec3 way = vec3_norm(vec3_sub(at[BONE[i].to + side], at[BONE[i].from + side]));
            j[BONE[i].to + side] =
                vec3_add(j[BONE[i].from + side], vec3_scale(way, BONE[i].long_m));
        }
        const Vec3 moved = vec3_sub(j[JOINT_ANKLE + side], at[JOINT_ANKLE + side]);
        j[JOINT_BALL + side] = vec3_add(at[JOINT_BALL + side], moved);
        j[JOINT_TOE + side] = vec3_add(at[JOINT_TOE + side], moved);
    }
}
