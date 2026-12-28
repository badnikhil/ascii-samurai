#include "arrows.h"

#include "clock.h"
#include "fnv.h"
#include "physics_constants.h"

#define SHAFT_M 0.008f /* its thickness */
#define SHAFT_M2 (0.25f * PI_F * SHAFT_M * SHAFT_M)
/* Drag against the section of the shaft, feathers and all: 1.5 in smooth flow, 2.6 in turbulent
 * (Miyazaki et al. 2013, in a wind tunnel; from memory). */
#define DRAG 2.6f
#define DRAG_PER_M (0.5f * AIR_DENSITY_KGM3 * DRAG * SHAFT_M2 / ARROW_KG)
#define TURNS_IN_S 0.05f /* by eye: the feathers bring it round to its way */

/* The tip pushes wood aside. The pressure that takes grows with the square of its density: about
 * 20 MPa at 400 kg/m^3, half of a Janka test of cedar (from memory). */
#define WOOD_PA 2.0e7f
#define WOOD_KG_PER_M3 400.0f
/* TASTE: the mean push of a straw target and of soil against it */
#define STRAW_N 230.0f
#define SOIL_N 260.0f

#define AIM_ROUNDS 6
#define AIM_STEPS (3 * SIM_HZ)

float arrow_energy_j(const Arrow *arrow) {
    return 0.5f * ARROW_KG * vec3_dot(arrow->mps, arrow->mps);
}

void arrow_fly(Arrow *arrow, Vec2 wind_mps, float dt_s) {
    const Vec3 through_air = vec3_sub(arrow->mps, (Vec3){ wind_mps.x, wind_mps.y, 0 });
    const float slows_per_s = DRAG_PER_M * vec3_len(through_air);
    const Vec3 was_mps = arrow->mps;
    arrow->mps = vec3_sub(arrow->mps, vec3_scale(through_air, slows_per_s * dt_s));
    arrow->mps.z -= GRAVITY_MPS2 * dt_s;
    arrow->was_tip = arrow->tip;
    arrow->was_way = arrow->way;
    arrow->tip = vec3_add(arrow->tip, vec3_scale(vec3_add(was_mps, arrow->mps), 0.5f * dt_s));
    const float turns = 1 - expf(-dt_s / TURNS_IN_S);
    arrow->way = vec3_norm(vec3_lerp(arrow->way, vec3_norm(arrow->mps), turns));
}

/* It shoots in thought, sees by how much it missed, and holds against that. */
bool arrow_aim(Vec3 from, Vec3 to, float mps, Vec2 wind_mps, Vec3 *out_way) {
    const Vec3 line = vec3_sub(to, from);
    const float far_m = vec3_len(line);
    Vec3 hold = to;
    for (int32_t round = 0; round < AIM_ROUNDS; round++) {
        const Vec3 way = vec3_norm(vec3_sub(hold, from));
        Arrow thought = { .tip = from, .way = way, .mps = vec3_scale(way, mps) };
        int32_t steps = 0;
        while (vec3_dot(vec3_sub(thought.tip, from), line) < far_m * far_m && steps < AIM_STEPS) {
            arrow_fly(&thought, wind_mps, SIM_DT_S);
            steps++;
        }
        if (steps == AIM_STEPS || steps == 0) {
            return false;
        }
        const float was_m = vec3_dot(vec3_sub(thought.was_tip, from), line) / far_m;
        const float is_m = vec3_dot(vec3_sub(thought.tip, from), line) / far_m;
        const float share = (far_m - was_m) / (is_m - was_m);
        const Vec3 passed = vec3_lerp(thought.was_tip, thought.tip, share);
        hold = vec3_add(hold, vec3_sub(to, passed));
        *out_way = way;
    }
    return true;
}

float arrow_deep_in_wood_m(float energy_j, float kg_per_m3) {
    const float denser = kg_per_m3 / WOOD_KG_PER_M3;
    return energy_j / (WOOD_PA * denser * denser * SHAFT_M2);
}

float arrow_deep_in_straw_m(float energy_j) {
    return energy_j / STRAW_N;
}

float arrow_deep_in_soil_m(float energy_j) {
    return energy_j / SOIL_N;
}

uint32_t arrows_hash(uint32_t hash, const Arrows *arrows) {
    for (int32_t i = 0; i < arrows_count(arrows); i++) {
        const Arrow *arrow = &arrows->all[i];
        const Vec3 now[] = { arrow->tip, arrow->way, arrow->mps };
        const float left[] = { (float)arrow->state, arrow->burns_s };
        hash = fnv1a_bytes(hash, now, sizeof now);
        hash = fnv1a_bytes(hash, left, sizeof left);
    }
    return hash;
}
