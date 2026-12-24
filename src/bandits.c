#include "bandits.h"

#include "hero_body.h"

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
