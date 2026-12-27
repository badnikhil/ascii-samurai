#include "fire_stand.h"

#include "hero_shape.h"

#define TORCH_WIDE_M 0.15f /* a smaller fire burns on a pole, a larger one in a bowl */

static void add_brazier(LookSet *set, Vec3 at, float foot_z);
static void add_torch(LookSet *set, Vec3 at, float foot_z);

void fire_stand_add(LookSet *set, Vec3 at, float wide_m, float up_m) {
    if (wide_m < TORCH_WIDE_M) {
        add_torch(set, at, at.z - up_m);
    } else {
        add_brazier(set, at, at.z - up_m);
    }
}

void fire_stand_rod(LookSet *set, Vec3 from, Vec3 to, Vec2 half_m, const SetWeave *weave) {
    const Vec3 along = vec3_norm(vec3_sub(to, from));
    const Vec3 any = fabsf(along.z) > 0.9f ? (Vec3){ 1, 0, 0 } : (Vec3){ 0, 0, 1 };
    const Vec3 aside = vec3_norm(vec3_cross(any, along)), over = vec3_cross(aside, along);
    const MeshRing rings[2] = {
        { from, vec3_scale(aside, half_m.x), vec3_scale(over, half_m.x) },
        { to, vec3_scale(aside, half_m.y), vec3_scale(over, half_m.y) },
    };
    Vec3 points[2 * 8];
    mesh_net_round(rings, 2, 8, points);
    set_net(set, points, 8, 2, true, weave);
}

/* an iron bowl on three legs */
static void add_brazier(LookSet *set, Vec3 at, float foot_z) {
    static const SetWeave IRON = { "%#H", SET_BEAM, { 0.040f, 0.050f }, 2.0f, 0.15f };
    static const Vec2 BOWL[] = { { 0.29f, 0.10f }, { 0.30f, 0.05f }, { 0.25f, -0.08f },
                                 { 0.12f, -0.16f }, { 0.01f, -0.18f } };
    set_turned(set, at, BOWL, 5, 12, &IRON);
    for (int32_t i = 0; i < 3; i++) {
        const float turn = TAU_F * ((float)i + 0.35f) / 3, c = cosf(turn), s = sinf(turn);
        fire_stand_rod(set, (Vec3){ at.x + 0.36f * c, at.y + 0.36f * s, foot_z },
                       (Vec3){ at.x + 0.24f * c, at.y + 0.24f * s, at.z },
                       (Vec2){ 0.022f, 0.022f }, &IRON);
    }
}

/* a pole with an iron basket */
static void add_torch(LookSet *set, Vec3 at, float foot_z) {
    static const SetWeave POLE = { "|H|I", SET_BEAM, { 0.040f, 0.090f }, 1.6f, 0.20f };
    static const SetWeave IRON = { "#", SET_BEAM, { 0.035f, 0.040f }, 2.2f, 0.10f };
    fire_stand_rod(set, (Vec3){ at.x, at.y, foot_z }, (Vec3){ at.x, at.y, at.z - 0.1f },
                   (Vec2){ 0.040f, 0.032f }, &POLE);
    fire_stand_rod(set, (Vec3){ at.x, at.y, at.z - 0.12f }, (Vec3){ at.x, at.y, at.z + 0.03f },
                   (Vec2){ 0.03f, 0.11f }, &IRON);
}
