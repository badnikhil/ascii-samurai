#include "bandit_parts.h"
#include "hash.h"
#include "hero_shape.h"

#define TAIL_ROWS 9
#define OVER_LEG_M 0.122f /* the coat from the bone; the trousers reach 0.108 */
#define TORN_SALT 0x70f2u

static Vec3 off_legs(const Limb leg[SIDE_COUNT], Vec3 at, float least_m);
static Vec3 sunk(const BanditFigure *f, const Limb leg[SIDE_COUNT], Vec3 at, float over_m,
                 float share);
static Vec3 thigh_of(const Limb *leg);

/* The skirts of the coat go round both legs and follow them, each column that leg it is nearer to;
 * their hem is torn. */
void bandit_tails(BanditFigure *f, const Dress *dress) {
    const Limb leg[SIDE_COUNT] = { bandit_leg_of(f, SIDE_LEFT), bandit_leg_of(f, SIDE_RIGHT) };
    const BodyAxes *hips = &f->pose.axes[TURNS_WITH_PELVIS];
    const Vec3 down = vec3_scale(hips->up, -1);
    const float thick = dress->trunk * f->size;
    const float raised =
        clampf(vec3_dot(hips->fwd, vec3_sub(thigh_of(&leg[SIDE_LEFT]), thigh_of(&leg[SIDE_RIGHT]))),
               -1, 1);
    Vec3 points[TAIL_ROWS * TAIL_COLS];
    for (int32_t col = 0; col < TAIL_COLS; col++) {
        const float turn = TAU_F * (float)col / TAIL_COLS, right = cosf(turn), ahead = sinf(turn);
        /* over a raised thigh the front goes with that leg, and the back with the other */
        const float with_right = shape_smooth(-0.75f, 0.75f, right - 0.9f * ahead * raised);
        const uint32_t kind = (uint32_t)f->man->kind;
        const float tear = hash_unit(col, (int32_t)kind, TORN_SALT);
        const float long_ = dress->tails * (1 - dress->torn * tear * tear);
        const Vec3 out = vec3_add(vec3_scale(hips->left, -right * 0.112f * thick),
                                  vec3_scale(hips->fwd, ahead * 0.128f * thick));
        const Vec3 loose = bandit_swung(f, SWING_COAT, ahead, -right);
        for (int32_t row = 0; row < TAIL_ROWS; row++) {
            const float t = (float)row / (TAIL_ROWS - 1), at = 2 * long_ * t; /* 1 at the knee */
            Vec3 place = { 0, 0, 0 };
            for (int32_t side = 0; side < SIDE_COUNT; side++) {
                const float share = side == SIDE_RIGHT ? with_right : 1 - with_right;
                const Limb *own = &leg[side];
                /* over the knee it hangs down in front of the shin, if that goes down */
                const Vec3 thigh = thigh_of(own);
                const Vec3 shin = vec3_norm(vec3_sub(own->joint[2], own->joint[1]));
                const float past =
                    shape_smooth(0.80f, 1.10f, at) * shape_smooth(0.2f, 0.7f, vec3_dot(shin, down));
                const Vec3 bone = vec3_norm(vec3_lerp(thigh, shin, past));
                const Vec3 turned = bandit_turned(out, down, bone);
                const Vec3 off =
                    vec3_scale(vec3_lerp(out, turned, shape_smooth(0, 0.35f, at)), 1 + 0.24f * t);
                place = vec3_add(place, vec3_scale(vec3_add(bandit_limb_at(own, at), off), share));
            }
            /* it begins under the belt */
            const Vec3 waist = bandit_on_hips(
                f, (Vec3){ ahead * 0.112f * dress->trunk, -right * 0.150f * dress->trunk, 0.100f });
            place = vec3_add(place, vec3_scale(loose, at * at * (0.8f + 0.4f * tear)));
            const Vec3 hangs = vec3_lerp(waist, place, shape_smooth(0, 0.30f, t));
            const float over_m = OVER_LEG_M * dress->leg * f->size;
            const Vec3 out_of = off_legs(leg, hangs, over_m * shape_smooth(0.05f, 0.35f, t));
            points[col + row * TAIL_COLS] =
                sunk(f, leg, out_of, over_m, shape_smooth(0.05f, 0.45f, t));
        }
    }
    bandit_net(
        f, &(NetCut){ TAIL_ROWS, TAIL_COLS, dress->shirt, 0.1f + dress->tails * 0.88f, 1.0f, 0 },
        points);
}

/* A place in the coat comes out of the legs, by the shortest way out of both. */
static Vec3 off_legs(const Limb leg[SIDE_COUNT], Vec3 at, float least_m) {
    for (int32_t i = 0; i < 2 * SIDE_COUNT; i++) {
        const Vec3 *joint = leg[i / 2].joint + i % 2;
        const Vec3 bone = vec3_sub(joint[1], joint[0]), from = vec3_sub(at, joint[0]);
        const float share = clampf(vec3_dot(from, bone) / vec3_dot(bone, bone), 0, 1);
        const Vec3 off = vec3_sub(from, vec3_scale(bone, share));
        const float far_m = fmaxf(vec3_len(off), 1e-4f);
        at = vec3_add(at, vec3_scale(off, fmaxf(least_m - far_m, 0) / far_m));
    }
    return at;
}

/* When he lies, cloth sinks onto what is under it: his legs, or the ground. */
static Vec3 sunk(const BanditFigure *f, const Limb leg[SIDE_COUNT], Vec3 at, float over_m,
                 float share) {
    const Vec3 *body = f->pose.joint;
    float ground_m = body[0].z;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        ground_m = fminf(ground_m, body[i].z);
    }
    const float lies = shape_smooth(0.45f, 0.28f, body[JOINT_PELVIS].z - ground_m) *
                       shape_smooth(0.80f, 0.45f, f->pose.axes[TURNS_WITH_PELVIS].up.z);
    ground_m += 0.012f;
    float under_m = ground_m;
    for (int32_t i = 0; i < 2 * SIDE_COUNT; i++) {
        const Vec3 *joint = leg[i / 2].joint + i % 2;
        const Vec3 bone = vec3_sub(joint[1], joint[0]), from = vec3_sub(at, joint[0]);
        const float flat = fmaxf(bone.x * bone.x + bone.y * bone.y, 1e-4f);
        const float along = clampf((from.x * bone.x + from.y * bone.y) / flat, 0, 1);
        const Vec3 on = vec3_add(joint[0], vec3_scale(bone, along));
        const float off_m = hypotf(at.x - on.x, at.y - on.y);
        if (off_m < over_m) {
            under_m = fmaxf(under_m, on.z + sqrtf(over_m * over_m - off_m * off_m));
        }
    }
    at.z = lerpf(at.z, fminf(at.z, under_m), lies * share);
    at.z = fmaxf(at.z, lerpf(at.z, ground_m, lies));
    return at;
}

static Vec3 thigh_of(const Limb *leg) {
    return vec3_norm(vec3_sub(leg->joint[1], leg->joint[0]));
}
