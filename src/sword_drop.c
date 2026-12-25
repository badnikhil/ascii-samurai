#include "sword_drop.h"

#include <math.h>

#include "fall.h"
#include "physics_constants.h"

#define ROUNDS 4
#define SPRINGS_BACK 0.28f /* steel on earth */
#define GRIP 0.55f
#define STICKS_MPS 0.12f
#define DOWN_M 0.10f
#define GUARD_M 0.036f /* it lies on its guard, the end of the hilt and the tip */
#define END_M 0.016f
#define TIP_M 0.007f
#define SLOWS_PER_S 4.0f /* what rolling and rattling cost, while it touches */
#define FLAT_PER_S 14.0f
#define FASTEST_MPS 9.0f
#define STILL_MPS 0.03f
#define STILL_FOR_S 0.15f
#define LONGEST_S 3.0f /* then it lies, also across a leg */
#define SAMPLES 5

static void small_step(SwordDrop *drop, const Skeleton *body, float ground_m);
static void keep_out_of(SwordDrop *drop, const Skeleton *body);
static void keep_above(SwordDrop *drop, float ground_m, const float down_mps[2]);
static void move_at(SwordDrop *drop, float share, Vec3 by);
static float tip_weight(const SwordDrop *drop);

void sword_drop_begin(SwordDrop *drop, const KatanaPose *before, const KatanaPose *now, float dt_s,
                      Vec2 long_m, Vec3 push_mps) {
    *drop = (SwordDrop){ .blade_m = long_m.x, .hilt_m = long_m.y, .flat = now->axes.left };
    const float along_m[2] = { -long_m.y, long_m.x };
    for (int32_t i = 0; i < 2; i++) {
        const Vec3 was = vec3_add(before->guard, vec3_scale(before->axes.fwd, along_m[i]));
        drop->at[i] = vec3_add(now->guard, vec3_scale(now->axes.fwd, along_m[i]));
        const Vec3 mps = vec3_add(vec3_scale(vec3_sub(drop->at[i], was), 1 / dt_s), push_mps);
        drop->was[i] = vec3_sub(drop->at[i], vec3_scale(mps, FALL_DT_S));
    }
}

void sword_drop_step(SwordDrop *drop, const Skeleton *body, float ground_m, float dt_s) {
    drop->hit_mps = 0;
    drop->left_s += dt_s;
    while (drop->left_s > 0.5f * FALL_DT_S && !drop->lies) {
        small_step(drop, body, ground_m);
        drop->left_s -= FALL_DT_S;
    }
}

KatanaPose sword_drop_pose(const SwordDrop *drop) {
    const Vec3 way = vec3_norm(vec3_sub(drop->at[1], drop->at[0]));
    const Vec3 left = vec3_norm(vec3_sub(drop->flat, vec3_scale(way, vec3_dot(drop->flat, way))));
    return (KatanaPose){ vec3_add(drop->at[0], vec3_scale(way, drop->hilt_m)),
                         body_axes_from(left, vec3_cross(way, left)) };
}

static void small_step(SwordDrop *drop, const Skeleton *body, float ground_m) {
    const float keeps =
        1 - SLOWS_PER_S * (drop->touched_s > 0 ? 1 + 6 * drop->touched_s : 0) * FALL_DT_S;
    const Vec3 began[2] = { drop->at[0], drop->at[1] };
    float down_mps[2];
    for (int32_t i = 0; i < 2; i++) {
        Vec3 way = vec3_scale(vec3_sub(drop->at[i], drop->was[i]), keeps);
        way = vec3_scale(way, fminf(1, FASTEST_MPS * FALL_DT_S / fmaxf(vec3_len(way), 1e-9f)));
        way.z -= GRAVITY_MPS2 * FALL_DT_S * FALL_DT_S;
        down_mps[i] = -way.z / FALL_DT_S;
        drop->was[i] = drop->at[i];
        drop->at[i] = vec3_add(drop->at[i], way);
    }
    drop->touches = false;
    for (int32_t round = 0; round < ROUNDS; round++) {
        keep_out_of(drop, body);
        const Vec3 off = vec3_sub(drop->at[1], drop->at[0]);
        const float long_m = drop->blade_m + drop->hilt_m, far_m = fmaxf(vec3_len(off), 1e-6f);
        const Vec3 by = vec3_scale(off, (long_m - far_m) / far_m);
        const float tip = tip_weight(drop);
        drop->at[1] = vec3_add(drop->at[1], vec3_scale(by, 1 - tip));
        drop->at[0] = vec3_sub(drop->at[0], vec3_scale(by, tip));
        keep_above(drop, ground_m, down_mps);
    }
    const bool is_down = fmaxf(drop->at[0].z, drop->at[1].z) < ground_m + DOWN_M;
    drop->touched_s += is_down && drop->touches ? FALL_DT_S : 0;
    if (drop->touches) { /* over on its flat side, the nearer one */
        drop->flat.z += copysignf(FLAT_PER_S * FALL_DT_S, drop->flat.z);
        drop->flat = vec3_norm(drop->flat);
    }
    const float moved_m =
        fmaxf(vec3_len(vec3_sub(drop->at[0], began[0])), vec3_len(vec3_sub(drop->at[1], began[1])));
    const bool is_flat = fabsf(drop->flat.z) > 0.98f;
    drop->still_s =
        moved_m < STILL_MPS * FALL_DT_S && is_flat && drop->touches ? drop->still_s + FALL_DT_S : 0;
    drop->age_s += FALL_DT_S;
    drop->lies = drop->still_s > STILL_FOR_S || drop->age_s > LONGEST_S;
}

/* the share of the whole that the tip bears, so that it balances where a sword does */
static float tip_weight(const SwordDrop *drop) {
    return (drop->hilt_m + 0.2f * drop->blade_m) / (drop->hilt_m + drop->blade_m);
}

/* a place on it, 0 the end of the hilt and 1 the tip, goes by so much */
static void move_at(SwordDrop *drop, float share, Vec3 by) {
    const float whole = share * share + (1 - share) * (1 - share);
    drop->at[0] = vec3_add(drop->at[0], vec3_scale(by, (1 - share) / whole));
    drop->at[1] = vec3_add(drop->at[1], vec3_scale(by, share / whole));
}

static void keep_out_of(SwordDrop *drop, const Skeleton *body) {
    static const struct {
        Joint joint;
        float round_m;
    } PART[] = { { JOINT_PELVIS, 0.17f }, { JOINT_WAIST, 0.17f },    { JOINT_NECK, 0.15f },
                 { JOINT_HEAD, 0.13f },   { JOINT_SHOULDER, 0.11f }, { JOINT_SHOULDER + 1, 0.11f },
                 { JOINT_KNEE, 0.09f },   { JOINT_KNEE + 1, 0.09f } };
    for (int32_t i = 0; i < SAMPLES; i++) {
        const float share = (float)i / (SAMPLES - 1);
        for (int32_t k = 0; k < (int32_t)(sizeof PART / sizeof PART[0]); k++) {
            const Vec3 at = vec3_lerp(drop->at[0], drop->at[1], share);
            Vec3 off = vec3_sub(at, body->joint[PART[k].joint]);
            const float far_m = fmaxf(vec3_len(off), 1e-3f);
            if (far_m < PART[k].round_m) { /* softly, or he would throw it */
                move_at(drop, share, vec3_scale(off, 0.02f * (PART[k].round_m - far_m) / far_m));
            }
        }
    }
}

static void keep_above(SwordDrop *drop, float ground_m, const float down_mps[2]) {
    const float guard = drop->hilt_m / (drop->hilt_m + drop->blade_m);
    const float share[3] = { 0, guard, 1 }, round_m[3] = { END_M, GUARD_M, TIP_M };
    for (int32_t i = 0; i < 3; i++) {
        const Vec3 at = vec3_lerp(drop->at[0], drop->at[1], share[i]);
        const float deep_m = ground_m + round_m[i] - at.z;
        if (deep_m <= 0) {
            continue;
        }
        drop->touches = true;
        const Vec3 was = vec3_lerp(drop->was[0], drop->was[1], share[i]);
        const float slid_m = hypotf(at.x - was.x, at.y - was.y);
        const bool sticks = slid_m < STICKS_MPS * FALL_DT_S;
        const float back = sticks ? 1 : fminf(GRIP * deep_m / slid_m, 1);
        move_at(drop, share[i], (Vec3){ (was.x - at.x) * back, (was.y - at.y) * back, deep_m });
        const float mps = lerpf(down_mps[0], down_mps[1], share[i]);
        if (mps > 0.25f) { /* it springs up; slower it stays */
            const float up_m = SPRINGS_BACK * mps * FALL_DT_S;
            const int32_t end = share[i] > 0.5f;
            drop->was[end].z = drop->at[end].z - up_m;
        } else {
            drop->was[0].z = fmaxf(drop->was[0].z, drop->at[0].z);
            drop->was[1].z = fmaxf(drop->was[1].z, drop->at[1].z);
        }
        if (mps > drop->hit_mps && mps > 0.25f) {
            drop->hit_mps = mps;
            drop->hit = (Vec3){ at.x, at.y, ground_m };
        }
    }
}
