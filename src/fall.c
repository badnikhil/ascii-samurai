#include "fall.h"

#include <string.h>

#include "fall_parts.h"
#include "hero_shape.h"
#include "physics_constants.h"
#include "rotation.h"

#define LIMIT_GIVES_MPS 2.0f
#define ROUNDS 6        /* over all ropes in a step */
#define GRIP 0.75f      /* friction of cloth and skin on earth, about */
#define AIR_PER_S 0.25f /* what limbs lose of their speed: joints are not free of friction */
#define DOWN_PER_S 6.0f /* the same once the trunk lies */
#define PROPPED_S 1.5f
#define THROWN_FOR_S 0.15f
#define TRUNK_RISES_MPS 0.15f
#define LIMBS_RISE_MPS 0.8f
#define TURN_LEAST 0.35f
#define KNEES_TURN_PER_S 6.0f
#define RISES_MPS 0.3f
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

static void small_step(Fall *fall, float ground_m);
static void flies_on(Fall *fall, float ground_m);
static float trunk_slides_mps(const Fall *fall);
static bool trunk_is_low(const Fall *fall, float ground_m);
static void reach_for_ground(Fall *fall, float ground_m);
static void joints_go_on(Fall *fall, bool is_down, float slides_mps);
static void note_hits(Fall *fall, float ground_m);
static void calm_down(Fall *fall, const Vec3 *began);
static bool lies_still(const Fall *fall, const Vec3 *began);
static void keep_ropes(Fall *fall);
static void push_apart(Fall *fall, int32_t a, int32_t b, Vec3 by);
static void turn_knees(Fall *fall);
static void keep_knees_forward(Fall *fall);
static void keep_turn(Fall *fall);
static void keep_arms_out(Fall *fall);
static void limits_give(Fall *fall);
static void keep_above(Fall *fall, float ground_m);
static void show(const Fall *fall, Skeleton *body);
static void turn_head(const Fall *fall, Skeleton *body);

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
            const Vec3 way = vec3_sub(fall_from_origin(fall, to[i]), fall->at[i]);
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
    if (fall->age_s == 0) {
        for (int32_t i = 0; i < JOINT_COUNT; i++) {
            fall->under_m[i] = fmaxf(ground_m + FALL_RADIUS_M[i] - fall->at[i].z, 0);
            fall->touched[i] = fall->at[i].z < ground_m + 1.5f * FALL_RADIUS_M[i];
        }
    }
    if (fall->is_thrown) {
        flies_on(fall, ground_m);
    }
    const float lies_s = fall->is_thrown ? fall->landed_s : fall->age_s;
    const float slides_mps = fall->is_thrown ? trunk_slides_mps(fall) : 0;
    /* or propped up on a knee or an elbow, after so long */
    const bool is_down = !fall->flies && slides_mps < SLIDES_FROM_MPS &&
                         (lies_s > PROPPED_S || trunk_is_low(fall, ground_m));
    fall->down_s += is_down ? FALL_DT_S : 0;
    joints_go_on(fall, is_down, slides_mps);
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
    if (!fall->flies) {
        limits_give(fall);
    }
    fall->age_s += FALL_DT_S;
    calm_down(fall, began);
    fall->still_s = is_down && lies_still(fall, began) ? fall->still_s + FALL_DT_S : 0;
    fall->rests = fall->still_s > STILL_FOR_S || lies_s > LONGEST_S;
}

/* until his trunk meets the ground */
static void flies_on(Fall *fall, float ground_m) {
    for (int32_t i = 0; i <= JOINT_SHOULDER + 1; i++) {
        fall->flies = fall->flies && fall->at[i].z > ground_m + 1.1f * FALL_RADIUS_M[i];
    }
    if (fall->flies && fall->at[JOINT_WAIST].z < fall->was[JOINT_WAIST].z) { /* on his way down */
        reach_for_ground(fall, ground_m);
    }
    fall->landed_s += fall->flies ? 0 : FALL_DT_S;
}

static float trunk_slides_mps(const Fall *fall) {
    const Vec3 slides = vec3_sub(fall->at[JOINT_WAIST], fall->was[JOINT_WAIST]);
    return hypotf(slides.x, slides.y) / FALL_DT_S;
}

static bool trunk_is_low(const Fall *fall, float ground_m) {
    return fall->at[JOINT_PELVIS].z - ground_m < 2 * TRUNK_M &&
           fall->at[JOINT_NECK].z - ground_m < 2.5f * TRUNK_M;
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

static void joints_go_on(Fall *fall, bool is_down, float slides_mps) {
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
}

/* each joint once: limp flesh does not bounce */
static void note_hits(Fall *fall, float ground_m) {
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        if (fall->touched[i] || fall->at[i].z > ground_m + FALL_RADIUS_M[i]) {
            continue;
        }
        fall->touched[i] = true;
        const float mps = FALL_WEIGHT[i] * (fall->was[i].z - fall->at[i].z) / FALL_DT_S;
        if (mps > fall->hit_mps) {
            fall->hit_mps = mps;
            fall->hit =
                (Vec3){ fall->origin.x + fall->at[i].x, fall->origin.y + fall->at[i].y, ground_m };
        }
    }
}

/* Once down, his last motion goes out of him, and with it the trembling of ropes that pull against
 * each other. */
static void calm_down(Fall *fall, const Vec3 *began) {
    const float calm = clampf((fall->down_s - CALMS_FROM_S) / CALMS_FOR_S, 0, 1);
    const float all = clampf((fall->down_s - CALMS_FROM_S) / CALMS_FOR_S - 1, 0, 1);
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        fall->at[i] = vec3_lerp(fall->at[i], began[i], calm * calm * (0.9f + 0.1f * all));
        fall->was[i] = vec3_lerp(fall->was[i], fall->at[i], calm * calm);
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
    const float share = FALL_WEIGHT[a] / (FALL_WEIGHT[a] + FALL_WEIGHT[b]);
    fall->at[b] = vec3_add(fall->at[b], vec3_scale(by, share));
    fall->at[a] = vec3_sub(fall->at[a], vec3_scale(by, 1 - share));
}

/* The way each knee points goes along with its leg, and as long as the leg hangs from the hips more
 * than it points back up at them, it comes round to where the hips face. */
static void turn_knees(Fall *fall) {
    const BodyAxes hips = fall_hips_of(fall->at);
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

/* An arm that he lies on cannot get so far out of the trunk as it should. Held to it, it would
 * press him off the ground that holds it, step for step, and he crawled away. */
static void limits_give(Fall *fall) {
    for (int32_t i = JOINT_ELBOW; i < JOINT_HIP; i++) {
        float *out_m = &fall->off_trunk_m[i - JOINT_ELBOW];
        const float lacks_m = *out_m - vec3_len(fall_off_trunk(fall, i));
        *out_m -= clampf(lacks_m, 0, LIMIT_GIVES_MPS * FALL_DT_S);
    }
}

/* elbows and hands stay out of it */
static void keep_arms_out(Fall *fall) {
    for (int32_t i = JOINT_ELBOW; i < JOINT_HIP; i++) {
        const Vec3 off = fall_off_trunk(fall, i);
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
        const float deep_m = ground_m + FALL_RADIUS_M[i] - in_m - fall->at[i].z;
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

/* The bones of the picture are exactly as long as he is, from the trunk outwards. */
static void show(const Fall *fall, Skeleton *body) {
    const BodyBuild *b = &fall->build;
    const Vec3 *at = fall->at;
    Vec3 *j = body->joint;
    body->pelvis = fall_hips_of(at);
    body->chest = fall_chest_of(at);
    j[JOINT_PELVIS] = vec3_lerp(at[JOINT_HIP], at[JOINT_HIP + 1], 0.5f);
    j[JOINT_WAIST] = vec3_add(j[JOINT_PELVIS], vec3_scale(body->pelvis.up, b->to_waist_m));
    j[JOINT_NECK] = vec3_add(j[JOINT_WAIST], vec3_scale(body->chest.up, b->to_neck_m));
    turn_head(fall, body);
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
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        j[i].x += fall->origin.x;
        j[i].y += fall->origin.y;
    }
}

/* he looks where he looked, turned with the breast and with the neck */
static void turn_head(const Fall *fall, Skeleton *body) {
    const Vec3 *at = fall->at;
    Vec3 *j = body->joint;
    const Vec3 to_head = vec3_norm(vec3_sub(at[JOINT_HEAD], at[JOINT_NECK]));
    j[JOINT_HEAD] = vec3_add(j[JOINT_NECK], vec3_scale(to_head, fall->build.to_head_m));
    const Vec3 up = body_axes_vector(&body->chest, fall->head.up), axis = vec3_cross(up, to_head);
    const float sine = vec3_len(axis);
    const Vec3 turn = vec3_scale(axis, atan2f(sine, vec3_dot(up, to_head)) / fmaxf(sine, 1e-5f));
    body->head = body_axes_from(
        rotation_apply(turn, body_axes_vector(&body->chest, fall->head.left)), to_head);
}
