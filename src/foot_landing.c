#include "foot_landing.h"

#include <math.h>

#include "physics_constants.h"
#include "rope_bridge.h"

/* how much of its stance the foot is ahead of the hips; walking less than half because the leg is
 * longer at its end, with the heel up */
#define WALK_STANCE_AHEAD 0.33f
#define RUN_STANCE_AHEAD 0.28f
/* off the middle line, see FOOT_ASIDE_M */
#define WALK_HALF_WIDTH_M 0.050f
#define RUN_HALF_WIDTH_M 0.060f /* less, and one leg of her hakama hides the other */
#define REST_FOOT_AHEAD_M 0.07f   /* the eased left foot, when she stands */
#define PUSH_MAX_M 0.22f          /* a lean moves the feet this far at most against the hips */
#define CATCH_S 0.15f             /* a whole swing of a foot that has to catch her */
#define TOES_STRAINED_RAD (-1.1f) /* no walk of its own puts a foot up on its ball like that */
#define OVERDUE_SWING 0.9f   /* so far on its way a foot comes down though its time has jumped */
#define LANDING_SINK_M 0.08f /* a step is not longer than the leg reaches with the hips so low */
#define LEG_REACH 0.9995f    /* of thigh and shank */
#define SOLE_HOLDS_M 0.10f   /* a step carries a foot that is no farther off its edge */

static Vec2 way_in(const HeroGait *gait, const GaitStep *now, float in_s);
static float way_to_rest(const HeroGait *gait, Vec2 vel);

float foot_landing_phase(const HeroGait *gait, int32_t side) {
    float phase = gait->phase + (side == SIDE_LEFT ? 0 : 0.5f);
    return phase - floorf(phase);
}

float foot_landing_in_s(const HeroGait *gait, const GaitStep *now, int32_t side) {
    const Foot *foot = &gait->foot[side], *other = &gait->foot[1 - side];
    const float swing_left = 1 - foot->swing;
    if (foot->swing > OVERDUE_SWING && foot_landing_phase(gait, side) < now->stride.duty) {
        return 0;
    }
    const float left_s = (1 - foot_landing_phase(gait, side)) / now->stride.rate_hz;
    const float whole_s = (1 - now->stride.duty) / now->stride.rate_hz;
    const bool falls =
        other->planted ? other->pitch_rad < TOES_STRAINED_RAD : other->swing <= foot->swing;
    if (falls && gait->run < 0.5f) {
        return fminf(left_s, swing_left * CATCH_S);
    }
    const float longest_s = gait->run < 0.5f ? left_s : swing_left * whole_s;
    return fmaxf(fminf(left_s, longest_s), swing_left * FOOT_SWING_MIN_S);
}

float foot_landing_heading(const HeroGait *gait, const GaitStep *now, float in_s) {
    const float then_s = in_s + 0.5f * now->stride.duty / now->stride.rate_hz;
    const float most = fabsf(remainderf(gait->facing_rad - gait->heading_rad, TAU_F));
    return gait->heading_rad + clampf(now->motion->turn_radps * then_s, -most, most);
}

Vec3 foot_landing_place(const HeroGait *gait, const GaitStep *now, int32_t side) {
    const HeroMotion *m = now->motion;
    const float swing_s = foot_landing_in_s(gait, now, side);
    const float ahead_s = lerpf(WALK_STANCE_AHEAD, RUN_STANCE_AHEAD, gait->run) * now->stride.duty /
                          now->stride.rate_hz;
    const Vec2 vel = { m->vel.x, m->vel.y };
    Vec2 push = vec2_scale(gait->accel, gait->build->hip_m / GRAVITY_MPS2);
    const float push_m = vec2_len(push);
    push = push_m > PUSH_MAX_M ? vec2_scale(push, PUSH_MAX_M / push_m) : push;
    Vec2 ahead = vec2_sub(way_in(gait, now, swing_s + ahead_s), push);
    const float ahead_m = vec2_len(ahead), rest_m = way_to_rest(gait, vel);
    ahead = ahead_m > rest_m ? vec2_scale(ahead, rest_m / ahead_m) : ahead;
    Vec2 at = { m->pos.x + ahead.x, m->pos.y + ahead.y };
    const float rest = 1 - gait->vigour;
    const float aside_m =
        side_sign(side) *
        lerpf(lerpf(FOOT_ASIDE_M, WALK_HALF_WIDTH_M, gait->vigour), RUN_HALF_WIDTH_M, gait->run);
    const float eased_m = side == SIDE_LEFT ? REST_FOOT_AHEAD_M * rest : 0;
    const float apart = gait->stance.keeps_split ? 1 : rest;
    const float stagger_m = eased_m - side_sign(side) * 0.5f * gait->stance.split_m * apart;
    const float heading = foot_landing_heading(gait, now, swing_s);
    const Vec2 fwd = { cosf(heading), sinf(heading) };
    at.x += fwd.x * stagger_m - fwd.y * aside_m;
    at.y += fwd.y * stagger_m + fwd.x * aside_m;
    /* no further from the hip, as it will be then, than the leg reaches with the hips sunk a bit */
    const Vec3 hip = foot_landing_hip(gait, now, side, swing_s),
               ground = foot_landing_ground(now, at);
    const float height_m = hip.z - ground.z - gait->build->ankle_m - LANDING_SINK_M;
    return foot_landing_ground(
        now, foot_landing_within((Vec2){ hip.x, hip.y }, at, leg_level_reach(gait->build, height_m)));
}

/* How far she goes in in_s. In a curve that is a chord, half as much turned as her way will be by
 * then; and her way turns no further than to where she wants to go. */
static Vec2 way_in(const HeroGait *gait, const GaitStep *now, float in_s) {
    const Vec2 vel = { now->motion->vel.x, now->motion->vel.y }, push = gait->accel;
    if (now->speed_mps < HERO_STILL_MPS) {
        return vec2_scale(vel, in_s);
    }
    const float turn_radps = (vel.x * push.y - vel.y * push.x) / vec2_dot(vel, vel);
    const float most = fabsf(remainderf(gait->facing_rad - atan2f(vel.y, vel.x), TAU_F));
    const float half_rad = clampf(turn_radps * in_s, -most, most) / 2;
    const float c = cosf(half_rad) * in_s, s = sinf(half_rad) * in_s;
    return (Vec2){ vel.x * c - vel.y * s, vel.x * s + vel.y * c };
}

/* How much further she goes while she slows down: no foot is needed beyond that. */
static float way_to_rest(const HeroGait *gait, Vec2 vel) {
    const float slows = -vec2_dot(gait->accel, vel); /* times her speed */
    const float speed_mps = vec2_len(vel);
    return slows > 0 ? speed_mps * speed_mps * speed_mps / (2 * slows) : INFINITY;
}

Vec3 foot_landing_hip(const HeroGait *gait, const GaitStep *now, int32_t side, float in_s) {
    const Vec3 hip = hero_pose_hip(gait, side);
    const Vec2 way = way_in(gait, now, in_s);
    const float then = gait->phase + now->stride.rate_hz * in_s;
    const float rise_m = hero_pose_hip_height(gait, now->posture, then) -
                         hero_pose_hip_height(gait, now->posture, gait->phase);
    return (Vec3){ hip.x + way.x, hip.y + way.y, hip.z + rise_m };
}

Vec3 foot_landing_ground(const GaitStep *now, Vec2 at) {
    return foot_landing_ground_near(now, at, 0);
}

Vec3 foot_landing_ground_near(const GaitStep *now, Vec2 at, float rim_m) {
    const Terrain *t = now->around->terrain;
    const Vec3 pos = now->motion->pos;
    const float ground_m = terrain_height(t, at.x, at.y), under_m = terrain_height(t, pos.x, pos.y);
    if (!now->motion->grounded || !now->around->colliders) { /* at her own height, wherever */
        return (Vec3){ at.x, at.y, pos.z + ground_m - under_m };
    }
    const float deck_m = rope_bridge_floor_m(now->around->colliders->deck, (Vec3){ at.x, at.y, pos.z });
    const TopQuery query = { at, SOLE_HOLDS_M, rim_m, pos.z, pos.z + HERO_STEP_M };
    return (Vec3){ at.x, at.y, fmaxf(fmaxf(ground_m, deck_m), top_under_m(now->around->colliders, &query)) };
}

float leg_reach_m(const BodyBuild *build) {
    return LEG_REACH * (build->thigh_m + build->shank_m);
}

float leg_level_reach(const BodyBuild *build, float height_m) {
    const float reach_m = leg_reach_m(build);
    return sqrtf(fmaxf(reach_m * reach_m - height_m * height_m, 0));
}

Vec2 foot_landing_within(Vec2 middle, Vec2 at, float radius_m) {
    const Vec2 away = vec2_sub(at, middle);
    const float away_m = vec2_len(away);
    return away_m <= radius_m ? at : vec2_add(middle, vec2_scale(away, radius_m / away_m));
}
