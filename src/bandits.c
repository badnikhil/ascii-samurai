#include "bandits.h"

#include "hero_body.h"

#define HAND_OPENS_S 0.25f

typedef struct {
    float stature_m, shoulders; /* times those of her proportions */
    float hips, blade_m, hilt_m;
} Measures;
/* taste, but for the swords: katana 71 cm, nodachi over 90 cm, wakizashi 30 to 60 cm */
static const Measures MEASURES[BANDIT_KINDS] = {
    [BANDIT_THROWER] = { 1.80f, 1.12f, 0.96f, BLADE_M, HILT_M },
    [BANDIT_HEAVY] = { 1.74f, 1.42f, 1.16f, 0.95f, 0.42f },
    [BANDIT_QUICK] = { 1.56f, 1.10f, 0.96f, 0.45f, 0.19f },
};

/* taste, set by eye: a coat of 0.55 m swings once in 1.1 s, hair in 0.85 s */
#define DAMPING 0.24f
#define HANGS 0.45f /* of its length, turned by a quarter */
#define CUFF_HANGS_M 0.05f
#define AIR_SHARE 0.35f
#define INTO_HIM_M 0.02f
#define FARTHEST 0.95f /* of its length */
#define JUMPED_M 1.5f  /* he was put somewhere else */

typedef struct {
    Vec3 at, out, down;
    float long_m, radps;
} Hanging;

typedef struct {
    Vec2 wind_mps;
    float ground_m;
} Air;

static void fall_with_him(Bandits *bandits, int32_t which, float ground_m, float dt_s);
static Hanging hanging_of(const BodyPose *pose, int32_t which);
static void swing(Bandits *bandits, int32_t which, const Air *air, float dt_s);

BodyBuild bandit_build(BanditKind kind) {
    const Measures *own = &MEASURES[kind];
    BodyBuild build = body_build_scaled(&HER_BUILD, own->stature_m / STATURE_M);
    build.half_shoulders_m *= own->shoulders;
    build.half_hips_m *= own->hips;
    build.to_head_m *= 0.88f; /* men with short necks */
    return build;
}

float bandit_blade_m(BanditKind kind) {
    return MEASURES[kind].blade_m;
}

float bandit_hilt_m(BanditKind kind) {
    return MEASURES[kind].hilt_m;
}

float bandit_curve_m(BanditKind kind, float along_m) {
    const float larger = MEASURES[kind].blade_m / BLADE_M;
    return larger * katana_curve_m(along_m / larger);
}

KatanaPose bandit_sheathed(const Bandit *bandit) {
    const BodyPose pose = body_pose_at(&bandit->body, 1);
    const Vec3 way = bandit->sheath.to_tip;
    const Vec3 left = vec3_cross(pose.axes[TURNS_WITH_PELVIS].up, way);
    return (KatanaPose){ bandit->sheath.mouth, body_axes_from(left, vec3_cross(way, left)) };
}

void bandits_fall(Bandits *bandits, int32_t which, Vec3 push_mps, uint32_t seed) {
    Bandit *man = &bandits->all[which];
    const BodyBuild build = bandit_build(man->kind);
    fall_begin(&bandits->fall[which], &man->body, push_mps, &build, seed);
    bandits->falls[which] = true;
}

void bandits_step(Bandits *bandits, const Terrain *terrain, Vec2 wind_mps, float dt_s) {
    for (int32_t i = 0; i < bandits->count; i++) {
        Bandit *man = &bandits->all[i];
        const Vec3 hips = man->body.joint[JOINT_PELVIS];
        /* level where he is; ponytail: ask the ground joint by joint when one falls on a slope */
        const float ground_m = terrain_height(terrain, hips.x, hips.y);
        if (bandits->falls[i]) {
            fall_with_him(bandits, i, ground_m, dt_s);
        }
        swing(bandits, i, &(Air){ wind_mps, ground_m }, dt_s);
    }
}

/* The sheath goes with his hips. ponytail: the swords stay where they are, whoever directs him lets
 * them fly; give them bodies of their own when the game needs them on the ground. */
static void fall_with_him(Bandits *bandits, int32_t which, float ground_m, float dt_s) {
    Bandit *man = &bandits->all[which];
    const BodyPose was = body_pose_at(&man->body, 1);
    fall_step(&bandits->fall[which], &man->body, ground_m, dt_s);
    const BodyPose now = body_pose_at(&man->body, 1);
    const BodyAxes *a = &was.axes[TURNS_WITH_PELVIS], *b = &now.axes[TURNS_WITH_PELVIS];
    const Vec3 at = vec3_sub(man->sheath.mouth, was.joint[JOINT_PELVIS]), way = man->sheath.to_tip;
    man->sheath_prev = man->sheath;
    man->sheath.mouth =
        vec3_add(now.joint[JOINT_PELVIS],
                 body_axes_vector(b, (Vec3){ vec3_dot(at, a->fwd), vec3_dot(at, a->left),
                                             vec3_dot(at, a->up) }));
    man->sheath.to_tip = body_axes_vector(
        b, (Vec3){ vec3_dot(way, a->fwd), vec3_dot(way, a->left), vec3_dot(way, a->up) });
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        man->grip[side] = fmaxf(man->grip[side] - dt_s / HAND_OPENS_S, 0);
    }
}

/* Where an end would be if it were stiff, which way out of him it lies, how long it hangs. */
static Hanging hanging_of(const BodyPose *pose, int32_t which) {
    const bool is_hair = which < SWING_COAT;
    if (which >= SWING_CUFF) {
        const int32_t side = which - SWING_CUFF;
        return (Hanging){ pose->joint[JOINT_WRIST + side],
                          { 0, 0, 0 },
                          vec3_scale(pose->axes[TURNS_WITH_CHEST].up, -1),
                          0.16f,
                          9.0f };
    }
    const float turn = TAU_F * (float)(which % SWING_WAYS) / SWING_WAYS;
    const BodyAxes *axes = &pose->axes[is_hair ? TURNS_WITH_CHEST : TURNS_WITH_PELVIS];
    const float out_m = is_hair ? 0.13f : 0.17f, long_m = is_hair ? 0.30f : 0.55f;
    const Vec3 out = body_axes_vector(axes, (Vec3){ cosf(turn), sinf(turn), 0 });
    const Vec3 from = pose->joint[is_hair ? JOINT_NECK : JOINT_PELVIS];
    return (
        Hanging){ vec3_add(from, vec3_add(vec3_scale(out, out_m), vec3_scale(axes->up, -long_m))),
                  out, vec3_scale(axes->up, -1), long_m, is_hair ? 7.5f : 5.7f };
}

/* A damped pendulum for each end: gravity draws it to straight below where it is held, air and its
 * own friction slow it, his body stops it.
 * ponytail: ends only, the mesh bends what is between; cloth.h when a skirt has to fold. */
static void swing(Bandits *bandits, int32_t which, const Air *air, float dt_s) {
    Bandit *man = &bandits->all[which];
    const BodyPose pose = body_pose_at(&man->body, 1);
    Vec3 *at = bandits->loose[which].at, *vel = bandits->loose[which].vel_mps;
    const bool begins = !bandits->loose[which].hangs;
    bandits->loose[which].hangs = true;
    for (int32_t i = 0; i < SWING_COUNT; i++) {
        const Hanging end = hanging_of(&pose, i);
        /* as far as he leans the end leaves him, towards the earth */
        const Vec3 lean = vec3_scale(vec3_sub((Vec3){ 0, 0, -1 }, end.down), HANGS * end.long_m);
        Vec3 rest = vec3_add(end.at, lean);
        rest.z -= i < SWING_CUFF ? 0 : CUFF_HANGS_M;
        if (begins || vec3_len(vec3_sub(at[i], rest)) > JUMPED_M) {
            at[i] = rest;
            vel[i] = (Vec3){ 0, 0, 0 };
        }
        const Vec3 still = { AIR_SHARE * air->wind_mps.x, AIR_SHARE * air->wind_mps.y, 0 };
        const float back = end.radps * end.radps, slows = 2 * DAMPING * end.radps;
        const Vec3 push = vec3_add(vec3_scale(vec3_sub(rest, at[i]), back),
                                   vec3_scale(vec3_sub(still, vel[i]), slows));
        vel[i] = vec3_add(vel[i], vec3_scale(push, dt_s));
        const Vec3 to = vec3_add(at[i], vec3_scale(vel[i], dt_s));
        Vec3 off = vec3_sub(to, end.at);
        const float in_m = -vec3_dot(off, end.out) - INTO_HIM_M; /* his body is there */
        off = in_m > 0 && i < SWING_CUFF ? vec3_add(off, vec3_scale(end.out, in_m)) : off;
        off = vec3_scale(off, fminf(1, FARTHEST * end.long_m / fmaxf(vec3_len(off), 1e-6f)));
        off.z = fmaxf(off.z, air->ground_m + 0.02f - end.at.z);
        const Vec3 now = vec3_add(end.at, off);
        vel[i] = vec3_add(vel[i], vec3_scale(vec3_sub(now, to), 1 / dt_s)); /* what stopped it */
        at[i] = now;
        man->swing_prev[i] = begins ? off : bandits->loose[which].off[i];
        man->swing[i] = bandits->loose[which].off[i] = off;
    }
}
