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

BodyBuild bandit_build(BanditKind kind) {
    const Measures *own = &MEASURES[kind];
    BodyBuild build = body_build_scaled(&HER_BUILD, own->stature_m / STATURE_M);
    build.half_shoulders_m *= own->shoulders;
    build.half_hips_m *= own->hips;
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

/* The sheath goes with his hips. ponytail: the swords stay where they are, whoever directs him lets
 * them fly; give them bodies of their own when the game needs them on the ground. */
void bandits_step(Bandits *bandits, const Terrain *terrain, float dt_s) {
    for (int32_t i = 0; i < bandits->count; i++) {
        Bandit *man = &bandits->all[i];
        if (!bandits->falls[i]) {
            continue;
        }
        const BodyPose was = body_pose_at(&man->body, 1);
        /* level where he lies; ponytail: ask the ground joint by joint when one falls on a slope */
        const Vec3 hips = was.joint[JOINT_PELVIS];
        const float ground_m = terrain_height(terrain, hips.x, hips.y);
        fall_step(&bandits->fall[i], &man->body, ground_m, dt_s);
        const BodyPose now = body_pose_at(&man->body, 1);
        const BodyAxes *a = &was.axes[TURNS_WITH_PELVIS], *b = &now.axes[TURNS_WITH_PELVIS];
        const Vec3 at = vec3_sub(man->sheath.mouth, was.joint[JOINT_PELVIS]),
                   way = man->sheath.to_tip;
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
}
