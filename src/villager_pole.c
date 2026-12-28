#include "villager_pole.h"

#include "physics_constants.h"
#include "villager_load.h"

#define ON_SHOULDER_M 0.055f /* the pole over the joint */
#define SWAY_LOSS_AFRAID_PER_S 9.0f /* then he holds the ropes */
#define SWAY_LOSS_PER_S 2.5f /* the ropes, and his hands that calm them; not measured */
/* Each half of the pole gives so that full pails bounce at 1.9 Hz, about the steps of who carries
 * them: an estimate, not measured. */
#define POLE_N_PER_M 2050.0f
#define END_KG 0.4f
#define PAIL_KG 2.5f
#define WATER_KG 11.5f
#define DAMPING 0.10f       /* of the critical */
#define JOLT_MOST_MPS2 7.0f /* a shoulder that jumps in the pose is no blow */
#define FILLS_S 6.0f        /* before he goes on */
#define PULL_S 1.15f        /* hand over hand */
#define PULL_BOW_RAD 0.13f
#define PULL_TWIST_RAD 0.45f

static float end_kg(const Villager *v, const Terrain *terrain, int32_t which);
static void bend(Villager *v, const Terrain *terrain, float shoulder_z, float dt_s);
static Vec3 pail_after(const Villager *v, int32_t which, float dt_s);
static float pull_at(const Villager *v);

float villager_pail_fill(const Villager *v) {
    const VillagerDay *day = &v->day;
    if (v->tool == TOOL_PAIL) {
        return v->pail.fill;
    }
    if (day->stage == DAY_NONE || day->round & 1) {
        return 1;
    }
    const bool draws = day->stage == DAY_THERE && day->left_s > 0;
    return draws ? clampf(1 - day->left_s / FILLS_S, 0, 1) : 0;
}

void villager_pole_hold(Villager *v, const Terrain *terrain, float dt_s) {
    VillagerLoad *load = &v->load;
    const VillagerFacing to = villager_facing(v);
    Vec3 on = v->gait.body.joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    on.z += ON_SHOULDER_M;
    bend(v, terrain, on.z, dt_s);
    load->grip = vec3_add(on, vec3_scale(to.fwd, VILLAGER_POLE_M / 2));
    load->foot = vec3_sub(on, vec3_scale(to.fwd, VILLAGER_POLE_M / 2));
    load->grip.z -= load->sag_m;
    load->foot.z -= load->sag_m;
    Vec3 hand = vec3_add(on, vec3_scale(to.fwd, 0.27f));
    hand.z -= 0.03f;
    villager_arm_to(v, SIDE_RIGHT, hand, vec3_add(to.fwd, (Vec3){ 0, 0, 0.6f }));
    load->swing = v->stoop > 0 ? load->swing + dt_s / PULL_S : 0;
    load->swing -= floorf(load->swing);
    if (v->stoop > 0) { /* the other hand draws up the bucket: the well is at his left */
        Vec3 rope = vec3_add(v->body.pos, vec3_scale(to.left, 0.52f));
        rope.z += lerpf(1.25f, 0.80f, pull_at(v));
        const Vec3 wrist = v->gait.body.joint[joint_of(JOINT_WRIST, SIDE_LEFT)];
        villager_arm_to(v, SIDE_LEFT, vec3_lerp(wrist, rope, v->stoop), to.left);
    }
    for (int32_t i = 0; dt_s > 0 && i < VILLAGER_BASKETS; i++) {
        Vec3 now = pail_after(v, i, dt_s);
        const float floor_m = terrain_height(terrain, now.x, now.y) + VILLAGER_BASKET_M;
        if (now.z < floor_m) { /* set down: it stays where it stands */
            now = load->basket[i];
            now.z = floor_m;
        }
        load->prev_basket[i] = load->basket[i];
        load->basket[i] = now;
    }
}

/* A mass on a spring that hangs from his shoulder; both ends as one. */
static void bend(Villager *v, const Terrain *terrain, float shoulder_z, float dt_s) {
    VillagerLoad *load = &v->load;
    const float kg = 0.5f * (end_kg(v, terrain, 0) + end_kg(v, terrain, 1));
    load->prev_sag_m = load->sag_m;
    if (dt_s <= 0) {
        load->sag_m = load->prev_sag_m = kg * GRAVITY_MPS2 / POLE_N_PER_M;
        load->sag_mps = load->shoulder_mps = 0;
        load->shoulder_z = shoulder_z;
        return;
    }
    const float up_mps = (shoulder_z - load->shoulder_z) / dt_s;
    const float jolt = clampf((up_mps - load->shoulder_mps) / dt_s, -JOLT_MOST_MPS2, JOLT_MOST_MPS2);
    const float per_s2 = POLE_N_PER_M / kg;
    load->sag_mps += (GRAVITY_MPS2 + jolt - per_s2 * load->sag_m -
                      2 * DAMPING * sqrtf(per_s2) * load->sag_mps) *
                     dt_s;
    load->sag_m += load->sag_mps * dt_s;
    load->shoulder_z = shoulder_z;
    load->shoulder_mps = up_mps;
}

/* what hangs there; a pail that stands on the ground does not */
static float end_kg(const Villager *v, const Terrain *terrain, int32_t which) {
    const Vec3 pail = v->load.basket[which];
    const bool stands = v->stoop > 0 && pail.z < terrain_height(terrain, pail.x, pail.y) +
                                                     VILLAGER_BASKET_M + 0.004f;
    return END_KG + (stands ? 0 : PAIL_KG + WATER_KG * villager_pail_fill(v));
}

/* it falls and swings on as far as its rope lets it (Verlet's step); what calms it is its sway
 * under the end of the pole, not the way he carries it along */
static Vec3 pail_after(const Villager *v, int32_t which, float dt_s) {
    const VillagerLoad *load = &v->load;
    const Vec3 at = load->basket[which], end = which == 0 ? load->grip : load->foot;
    const Vec3 went = vec3_sub(at, load->prev_basket[which]);
    const Vec3 end_went = vec3_sub(end, which == 0 ? load->prev_grip : load->prev_foot);
    const bool is_afraid = v->does == VILLAGER_FEARS_FIRE;
    const float loss_per_s = is_afraid ? SWAY_LOSS_AFRAID_PER_S : SWAY_LOSS_PER_S;
    const Vec3 lost = vec3_scale(vec3_sub(went, end_went), loss_per_s * dt_s);
    Vec3 now = vec3_add(at, vec3_sub(went, lost));
    now.z -= GRAVITY_MPS2 * dt_s * dt_s;
    const Vec3 rope = vec3_sub(now, end);
    const float long_m = vec3_len(rope);
    return long_m > VILLAGER_ROPE_M ? vec3_add(end, vec3_scale(rope, VILLAGER_ROPE_M / long_m))
                                    : now;
}

/* 0 the hand is up at the rope .. 1 it has pulled it down */
static float pull_at(const Villager *v) {
    return 0.5f - 0.5f * cosf(TAU_F * v->load.swing);
}

float villager_pole_twist_rad(const Villager *v) {
    return PULL_TWIST_RAD * v->stoop;
}

float villager_pole_bow_rad(const Villager *v) {
    return PULL_BOW_RAD * pull_at(v) * v->stoop;
}
