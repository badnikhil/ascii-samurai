#include "thrown_katana.h"

#include "fnv.h"
#include "hero_sword.h"
#include "physics_constants.h"
#include "rotation.h"

#define CURVE_M 0.019f

static BodyAxes turned(const BodyAxes *axes, Vec3 turn);
static Vec3 balance_of(const KatanaPose *pose);

/* The way there is worked out backwards from its end. */
void katana_throw(ThrownKatana *katana, const KatanaThrow *how) {
    const float t = how->flight_s;
    const Vec3 end_mps = vec3_scale(how->hits.axes.fwd, how->speed_mps),
               end = balance_of(&how->hits);
    KatanaPose pose = { .axes = turned(&how->hits.axes, vec3_scale(how->spin_radps, -t)) };
    *katana = (ThrownKatana){ .state = KATANA_FLIES, .spin_radps = how->spin_radps };
    katana->vel_mps = vec3_add(end_mps, (Vec3){ 0, 0, GRAVITY_MPS2 * t });
    katana->balance = vec3_sub(end, vec3_scale(end_mps, t));
    katana->balance.z -= 0.5f * GRAVITY_MPS2 * t * t;
    pose.guard = vec3_sub(katana->balance, vec3_scale(pose.axes.fwd, SWORD_BALANCE_M));
    katana->pose = katana->prev = pose;
}

void katana_step(ThrownKatana *katana, float dt_s) {
    katana->prev = katana->pose;
    if (katana->state != KATANA_FLIES) {
        return;
    }
    katana->balance = vec3_add(katana->balance, vec3_scale(katana->vel_mps, dt_s));
    katana->balance.z -= 0.5f * GRAVITY_MPS2 * dt_s * dt_s;
    katana->vel_mps.z -= GRAVITY_MPS2 * dt_s;
    KatanaPose *pose = &katana->pose;
    pose->axes = turned(&pose->axes, vec3_scale(katana->spin_radps, dt_s));
    pose->guard = vec3_sub(katana->balance, vec3_scale(pose->axes.fwd, SWORD_BALANCE_M));
}

void katana_hold(ThrownKatana *katana, const KatanaPose *pose) {
    katana->state = KATANA_HELD;
    katana->pose = *pose;
    katana->balance = balance_of(pose);
}

KatanaPose katana_at(const ThrownKatana *katana, float alpha) {
    const KatanaPose *a = &katana->prev, *b = &katana->pose;
    return (KatanaPose){ vec3_lerp(a->guard, b->guard, alpha),
                         body_axes_from(vec3_lerp(a->axes.left, b->axes.left, alpha),
                                        vec3_lerp(a->axes.up, b->axes.up, alpha)) };
}

Vec3 katana_tip(const KatanaPose *pose) {
    return vec3_add(pose->guard, vec3_scale(pose->axes.fwd, BLADE_M));
}

float katana_curve_m(float along_m) {
    const float share = along_m / BLADE_M;
    return CURVE_M * 4 * share * (1 - share);
}

uint32_t katana_hash(const ThrownKatana *katana) {
    const uint8_t state = (uint8_t)katana->state;
    const Vec3 all[] = { katana->pose.guard,   katana->pose.axes.fwd, katana->pose.axes.left,
                         katana->pose.axes.up, katana->balance,       katana->vel_mps,
                         katana->spin_radps };
    return fnv1a_bytes(fnv1a_bytes(FNV1A_OFFSET_BASIS, &state, sizeof state), all, sizeof all);
}

static BodyAxes turned(const BodyAxes *axes, Vec3 turn) {
    return body_axes_from(rotation_apply(turn, axes->left), rotation_apply(turn, axes->up));
}

static Vec3 balance_of(const KatanaPose *pose) {
    return vec3_add(pose->guard, vec3_scale(pose->axes.fwd, SWORD_BALANCE_M));
}
