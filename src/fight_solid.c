/* fight_solid: nothing goes into anything. A part of a step that would end with a blade in a body
 * or through a blade is not taken: whoever closes on it is where he was. */
#include <string.h>

#include "fighter_parts.h"

#define ARM_LEAST 0.38f /* folded: the elbow at some 135 degrees */
#define ROLL_KGM2 0.012f
#define LEGEND_KG 1e5f
#define DEEP_M 0.0035f /* a part of a step that ends deeper is not taken */
#define DRAWS_MPS 0.8f /* a pinched blade, out along itself */
#define EASES_S 0.15f
#define BACK_KEEPS 0.5f /* of the speed of his hips */

typedef struct {
    float deep_m;
    int32_t who, whom; /* whose blade is so deep in whom, or in whose blade */
} Clash;

static Clash worst_clash(const Fight *fight, const SteelFighter was[], const Terrain *terrain,
                         float part_s);
static void goes_back(Fighter *f, const FighterBefore *b);

SteelFighter fighter_steel(const Fighter *f, const Vec3 was[JOINT_COUNT], const Terrain *terrain,
                           float dt_s) {
    SteelFighter steel = {
        .pose = f->sword.pose,
        .vel_mps = vec3_scale(f->sword.vel_mps, pace_of(f)),
        .spin_radps = vec3_scale(f->sword.spin_radps, pace_of(f)),
        .kg = fighter_sword_kg(f),
        .turn_kgm2 = fighter_sword_turn_kgm2(f),
        .roll_kgm2 = ROLL_KGM2,
        .long_m = f->make.blade_m,
        .is_held = f->phase != PHASE_FALLS && f->sword.where == SWORD_IN_HANDS,
        .is_loose = f->sword.where != SWORD_IN_HANDS || f->wish.flies > 0,
        .grip_m = { f->grip[SIDE_LEFT] < 1 ? -1 : STANCE_LEFT_GRIP_M, STANCE_RIGHT_GRIP_M },
        .arm_most_m = ARM_MOST * arm_m_of(f),
        .arm_least_m = ARM_LEAST * arm_m_of(f),
        .body = body_shape(&f->body, was, &f->make.build, f->make.hat_radius_m, f->make.hat_apex_m,
                           dt_s),
        .ground_m = terrain_height(terrain, f->sword.pose.guard.x, f->sword.pose.guard.y)
    };
    if (f->make.legend) { /* no force moves it, and no arm holds it back */
        steel.kg = steel.turn_kgm2 = steel.roll_kgm2 = LEGEND_KG;
        steel.is_held = false;
        steel.is_hers = true;
    }
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const int32_t joint = JOINT_SHOULDER + side;
        steel.shoulder[side] = f->body.joint[joint];
        if (was) {
            steel.shoulder_mps[side] =
                vec3_scale(vec3_sub(f->body.joint[joint], was[joint]), 1 / dt_s);
        }
    }
    return steel;
}

void fight_remember(FightBefore *before, const Fight *fight, const Terrain *terrain, float part_s) {
    for (int32_t i = 0; i < fight->count; i++) {
        const Fighter *f = &fight->all[i];
        before->of[i] = (FighterBefore){ .hips = f->hips,
                                         .hips_mps = f->hips_mps,
                                         .face_rad = f->face_rad,
                                         .chest_rad = f->chest_rad,
                                         .lean = f->lean,
                                         .sword = f->sword,
                                         .wants = f->wants };
        memcpy(before->of[i].foot, f->foot, sizeof f->foot);
        memcpy(before->joint[i], f->body.joint, sizeof before->joint[i]);
        before->steel[i] = fighter_steel(f, NULL, terrain, part_s);
    }
}

/* Whoever closes on a blade goes back, at rest against it; if that is not enough, he whose blade
 * it is too. So a blade can always leave. */
void fight_hold_back(Fight *fight, FightBefore *before, const Terrain *terrain, float part_s) {
    int32_t who, whom;
    float before_m = -1; /* PERF: only asked for if this part of the step ends too deep */
    bool is_back[FIGHTERS_MAX] = { false };
    for (int32_t round = 0; round < 2 * fight->count; round++) {
        const Clash clash = worst_clash(fight, before->steel, terrain, part_s);
        if (clash.deep_m <= DEEP_M) {
            return;
        }
        if (before_m < 0) {
            before_m = fight_steel_depth(before->steel, fight->count, &who, &whom);
        }
        if (clash.deep_m <= before_m) {
            return;
        }
        fight->held_back++;
        const int32_t back = is_back[clash.whom] ? clash.who : clash.whom;
        Fighter *f = &fight->all[back];
        is_back[back] = true;
        goes_back(f, &before->of[back]);
        if (back == clash.who && !f->make.legend) { /* out along itself it always can */
            const Vec3 draws = vec3_scale(f->sword.pose.axes.fwd, -DRAWS_MPS * part_s);
            f->sword.pose.guard = vec3_add(f->sword.pose.guard, draws);
            before->of[back].sword.pose = f->sword.pose;
        }
    }
}

static Clash worst_clash(const Fight *fight, const SteelFighter was[], const Terrain *terrain,
                         float part_s) {
    SteelFighter now[FIGHTERS_MAX];
    for (int32_t i = 0; i < fight->count; i++) {
        now[i] = fighter_steel(&fight->all[i], NULL, terrain, part_s);
    }
    Clash worst;
    worst.deep_m = fight_steel_depth(now, fight->count, &worst.who, &worst.whom);
    for (int32_t a = 0; a < fight->count; a++) {
        for (int32_t b = a + 1; b < fight->count; b++) {
            if (fight_steel_jumped(was, now, a, b)) { /* through it: deeper than anything */
                worst = (Clash){ 1, a, b };
            }
        }
    }
    return worst;
}

static void goes_back(Fighter *f, const FighterBefore *b) {
    f->hips = b->hips;
    f->face_rad = b->face_rad;
    f->chest_rad = b->chest_rad;
    f->lean = b->lean;
    f->wants = b->wants; /* feet and hips too, or his legs close on the blade */
    f->eases_s = EASES_S;
    if (f->steps_off_s <= 0) {
        memcpy(f->foot, b->foot, sizeof f->foot);
    }
    f->sword.pose = b->sword.pose;
    f->hips_mps = vec3_scale(b->hips_mps, BACK_KEEPS);
    f->face_radps = f->chest_radps = 0;
    f->lean_ps = (Vec2){ 0, 0 };
    f->sword.vel_mps = f->sword.spin_radps = (Vec3){ 0, 0, 0 };
    if (f->phase != PHASE_FALLS) {
        fighter_pose_body(f);
    }
}
