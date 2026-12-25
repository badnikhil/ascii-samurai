#include "fight_feet.h"

#include "physics_constants.h"

#define AHEAD_M 0.22f
#define ASIDE_M 0.10f
#define STEP_S 0.24f
#define STEPS_FROM_M 0.10f
#define LIFT_M 0.05f

static Vec2 place_of(int32_t side, const FeetWish *wish, float ahead_s) {
    const float ahead_m = side == SIDE_RIGHT ? AHEAD_M : -AHEAD_M;
    const Vec2 off = vec2_rot((Vec2){ ahead_m - 0.06f, side_sign(side) * ASIDE_M }, wish->face_rad);
    const Vec2 hips = { wish->hips.x, wish->hips.y };
    return vec2_add(vec2_add(hips, off), vec2_scale(wish->hips_mps, ahead_s));
}

void fight_feet_step(FighterFoot foot[SIDE_COUNT], const FeetWish *wish, const BodyBuild *build,
                     const Terrain *terrain, float dt_s) {
    (void)build;
    int32_t worst = -1;
    float worst_m = STEPS_FROM_M;
    bool all_stand = true;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        FighterFoot *f = &foot[side];
        if (f->left_s > 0) {
            f->left_s = fmaxf(f->left_s - dt_s, 0);
            all_stand = false;
            if (f->left_s <= 0) {
                f->from = f->to;
                f->from_rad = f->to_rad;
            }
            continue;
        }
        const Vec2 to = place_of(side, wish, 0.18f);
        const float off_m = hypotf(to.x - f->to.x, to.y - f->to.y);
        if (off_m > worst_m) {
            worst_m = off_m;
            worst = side;
        }
    }
    if (all_stand && worst >= 0) {
        FighterFoot *f = &foot[worst];
        const Vec2 to = place_of(worst, wish, 0.30f);
        f->from = f->to;
        f->from_rad = f->to_rad;
        f->to = (Vec3){ to.x, to.y, terrain_height(terrain, to.x, to.y) };
        f->to_rad = wish->face_rad + (worst == SIDE_LEFT ? 0.5f : 0);
        f->step_s = f->left_s = STEP_S * (1 - 0.3f * wish->hurry);
    }
}

Vec2 fight_feet_hold(const FighterFoot foot[SIDE_COUNT], Vec2 hips, const BodyBuild *build) {
    const float most_m = 0.62f * (build->thigh_m + build->shank_m);
    for (int32_t round = 0; round < 3; round++) {
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            if (foot[side].left_s > 0) {
                continue;
            }
            const Vec2 at = { foot[side].to.x, foot[side].to.y }, way = vec2_sub(hips, at);
            const float far_m = vec2_len(way);
            if (far_m > most_m) {
                hips = vec2_add(at, vec2_scale(way, most_m / far_m));
            }
        }
    }
    return hips;
}

StanceFoot fight_foot_now(const FighterFoot *foot) {
    if (foot->left_s <= 0) {
        return (StanceFoot){ foot->to, foot->to_rad, 0 };
    }
    const float t = 1 - foot->left_s / foot->step_s, s = t * t * (3 - 2 * t);
    StanceFoot now = { vec3_lerp(foot->from, foot->to, s),
                       foot->from_rad + s * remainderf(foot->to_rad - foot->from_rad, TAU_F),
                       0.03f * sinf(PI_F * t) };
    now.at.z += LIFT_M * sinf(PI_F * t);
    return now;
}
