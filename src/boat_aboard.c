#include "boat_aboard.h"

#include <math.h>

#include "stance.h"

#define NEAR_M 3.2f       /* E works so far from the place */
#define DEEP_M 0.72f      /* she gets in and out where it is no deeper */
#define SHALLOW_M 0.40f   /* and by the side of the oar, if it is no deeper than this */
#define SLOW_MPS 0.35f
#define STANDS_AHEAD_M (-1.12f) /* on the boat, beside the handle */
#define STANDS_ASIDE_M 0.22f
#define SIDE_OUT_M 1.10f /* from the middle to where she stands beside it */
#define BOW_OUT_M 2.75f
#define FACES_RAD 1.15f  /* from the bow, towards the handle */
#define STEP_S 0.50f
#define STEP_M 0.46f
#define OVER_RIM_M 0.10f
#define FEET_APART_M 0.085f
#define FOOT_AHEAD_M 0.17f /* as she rows: the one next to the bow, and the other one so far back */
#define JOINS_S 0.30f    /* from the posture of her gait, and back into it */
#define GRIPS_PER_S 2.6f
#define SWAYS_M 0.10f
#define LEAN_LEAST 0.10f
#define LEAN_SWAYS 0.17f
#define KNEES_M 0.075f
#define PALM_M (0.55f * HAND_M)
#define HULL_HALF_M 0.62f

/* ---- where to ---- */

static float depth_at(const Boat *boat, const Terrain *terrain, Vec2 at) {
    return boat->level_m - terrain_height(terrain, at.x, at.y);
}

static Vec2 in_world(const Boat *boat, Vec2 local) {
    const Vec3 at = boat_point(&boat->pose, (Vec3){ local.x, local.y, 0 });
    return (Vec2){ at.x, at.y };
}

/* beside the oar when it is shallow there, else before the bow */
static bool find_ashore(const Boat *boat, const Terrain *terrain, float side, Vec2 *out) {
    const Vec2 beside = in_world(boat, (Vec2){ STANDS_AHEAD_M, side * SIDE_OUT_M });
    const Vec2 bow = in_world(boat, (Vec2){ BOW_OUT_M, 0 });
    const float beside_m = depth_at(boat, terrain, beside), bow_m = depth_at(boat, terrain, bow);
    *out = beside_m < SHALLOW_M || beside_m <= bow_m ? beside : bow;
    return fminf(beside_m, bow_m) < DEEP_M;
}

bool aboard_begin(Aboard *aboard, const Boat *boat, const Terrain *terrain, const Entity *her) {
    if (!boat->is_there || aboard->state != ABOARD_NOT) {
        return false;
    }
    const Vec2 at = { her->pos.x, her->pos.y };
    const float side = boat_local(&boat->pose, at).y < 0 ? -1 : 1;
    Vec2 ashore;
    if (!find_ashore(boat, terrain, side, &ashore) || vec2_len(vec2_sub(ashore, at)) > NEAR_M) {
        return false;
    }
    *aboard = (Aboard){ .state = ABOARD_GOES, .side = side, .ashore = ashore };
    return true;
}

bool aboard_leave(Aboard *aboard, const Boat *boat, const Terrain *terrain) {
    Vec2 ashore;
    if (aboard->state != ABOARD_ROWS || boat_speed_mps(boat) > SLOW_MPS ||
        !find_ashore(boat, terrain, aboard->side, &ashore)) {
        return false;
    }
    aboard->state = ABOARD_GETS_OUT;
    aboard->ashore = ashore;
    aboard->time_s = 0;
    return true;
}

/* ---- her way over the rim ---- */

static Vec2 her_stand(const Aboard *aboard, const Boat *boat) {
    return in_world(boat, (Vec2){ STANDS_AHEAD_M, aboard->side * STANDS_ASIDE_M });
}

static int32_t steps_of(const Aboard *aboard, const Boat *boat) {
    const float long_m = vec2_len(vec2_sub(aboard->ashore, her_stand(aboard, boat)));
    return (int32_t)fmaxf(ceilf(long_m / STEP_M), 2);
}

/* one more brings the feet together */
static float way_s(const Aboard *aboard, const Boat *boat) {
    return STEP_S * (float)(steps_of(aboard, boat) + 1);
}

void aboard_step(Aboard *aboard, const Boat *boat, float dt_s) {
    aboard->time_s += dt_s;
    const bool is_over = aboard_carries(aboard) && aboard->time_s >= way_s(aboard, boat);
    if (aboard->state == ABOARD_GETS_IN && is_over) {
        aboard->state = ABOARD_ROWS;
        aboard->time_s = 0;
    } else if (aboard->state == ABOARD_GETS_OUT && is_over) {
        *aboard = (Aboard){ .state = ABOARD_NOT };
        return;
    }
    const float to = aboard->state == ABOARD_ROWS ? 1 : 0;
    aboard->grips = clampf(aboard->grips + copysignf(GRIPS_PER_S * dt_s, to - 0.5f), 0, 1);
    const float looks = boat->wish.left * 0.4f;
    aboard->looks_rad += (looks - aboard->looks_rad) * (1 - expf(-4 * dt_s));
}

static float rows_facing(const Aboard *aboard, const Boat *boat) {
    return boat->pose.heading_rad - aboard->side * FACES_RAD;
}

/* on the boards, or on the ground beside the boat */
static Vec3 on_floor(const Boat *boat, const Terrain *terrain, Vec2 at) {
    const Vec2 local = boat_local(&boat->pose, at);
    if (boat_has_deck(local)) {
        const float up_m = fmaxf(boat_rib_at(local.x).low_z + 0.02f, BOAT_DECK_M);
        return (Vec3){ at.x, at.y, boat_point(&boat->pose, (Vec3){ local.x, local.y, up_m }).z };
    }
    return (Vec3){ at.x, at.y, terrain_height(terrain, at.x, at.y) };
}

/* where a foot is that has come so far: 0 the beginning of the way .. 1 its end */
static Vec2 foot_at(const Aboard *aboard, const Boat *boat, int32_t side, float share) {
    const bool gets_in = aboard->state != ABOARD_GETS_OUT;
    const float on_way = gets_in ? share : 1 - share; /* 1: at the oar */
    const Vec2 stand = her_stand(aboard, boat), way = vec2_sub(stand, aboard->ashore);
    const Vec2 goes = vec2_norm(gets_in ? way : vec2_scale(way, -1));
    if (on_way >= 1) {
        const float faces = rows_facing(aboard, boat);
        const float ahead = side_sign(side) == aboard->side ? FOOT_AHEAD_M : -FOOT_AHEAD_M;
        return vec2_add(stand, vec2_rot((Vec2){ ahead, side_sign(side) * FEET_APART_M }, faces));
    }
    const Vec2 aside = { -goes.y * side_sign(side) * FEET_APART_M,
                         goes.x * side_sign(side) * FEET_APART_M };
    return vec2_add(vec2_add(aboard->ashore, vec2_scale(way, on_way)), aside);
}

AboardPlace aboard_place(const Aboard *aboard, const Boat *boat, const Terrain *terrain) {
    AboardPlace place = { .faces_rad = rows_facing(aboard, boat) };
    if (aboard->state == ABOARD_ROWS) {
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            place.sole[side] = on_floor(boat, terrain, foot_at(aboard, boat, side, 1));
        }
        place.feet = on_floor(boat, terrain, her_stand(aboard, boat));
        place.hips = (Vec2){ place.feet.x, place.feet.y };
        place.on_boat = 1;
        return place;
    }
    const int32_t steps = steps_of(aboard, boat);
    const float along = clampf(aboard->time_s / STEP_S, 0, (float)steps + 0.999f);
    const int32_t nth = (int32_t)along; /* this step ends (nth + 1) / steps of the way */
    const float part = along - (float)nth, eased = smoothf(0.08f, 0.92f, part);
    const float per = 1 / (float)steps;
    const int32_t goes = nth % 2, stays = 1 - goes;
    const Vec2 from = foot_at(aboard, boat, goes, fmaxf((float)(nth - 1) * per, 0));
    const Vec2 to = foot_at(aboard, boat, goes, fminf((float)(nth + 1) * per, 1));
    const Vec3 low = on_floor(boat, terrain, from), high = on_floor(boat, terrain, to);
    Vec3 sole = vec3_lerp(low, high, eased);
    const bool crosses = boat_has_deck(boat_local(&boat->pose, from)) !=
                         boat_has_deck(boat_local(&boat->pose, to));
    const float rim_m = boat->pose.at.z + 0.46f + OVER_RIM_M;
    const float top_m = crosses ? fmaxf(rim_m, fmaxf(low.z, high.z)) : fmaxf(low.z, high.z) + 0.09f;
    sole.z += 4 * part * (1 - part) * fmaxf(top_m - 0.5f * (low.z + high.z), 0);
    place.sole[goes] = sole;
    place.sole[stays] =
        on_floor(boat, terrain, foot_at(aboard, boat, stays, fminf((float)nth * per, 1)));
    /* her weight goes over from the one that stays to the one that lands */
    const float over = smoothf(0.35f, 1, part);
    const Vec3 stands = place.sole[stays];
    const Vec2 middle = vec2_lerp((Vec2){ sole.x, sole.y }, (Vec2){ stands.x, stands.y }, 0.5f);
    place.hips = middle;
    place.feet = (Vec3){ middle.x, middle.y, lerpf(stands.z, high.z, over) };
    const float stays_on = boat_has_deck(boat_local(&boat->pose, (Vec2){ stands.x, stands.y }));
    const float lands_on = boat_has_deck(boat_local(&boat->pose, to));
    place.on_boat = lerpf(stays_on, lands_on, over);
    /* she looks where she goes, and turns to the oar in the last steps */
    const bool gets_in = aboard->state != ABOARD_GETS_OUT;
    Vec2 way = vec2_sub(her_stand(aboard, boat), aboard->ashore);
    way = gets_in ? way : vec2_scale(way, -1);
    const float way_rad = atan2f(way.y, way.x);
    const float at = along / (float)(steps + 1);
    const float turned = gets_in ? smoothf(0.45f, 1, at) : 1 - smoothf(0, 0.4f, at);
    place.faces_rad = way_rad + turned * remainderf(place.faces_rad - way_rad, TAU_F);
    return place;
}

/* ---- her joints ---- */

static void hold(Skeleton *body, int32_t side, Vec3 at, Vec3 fingers, Vec3 palm, float share) {
    const ArmGoal goal = { .wrist = vec3_sub(at, vec3_scale(fingers, PALM_M)),
                           .fingers = fingers,
                           .pole = body_axes_vector(&body->chest,
                                                    (Vec3){ -0.3f, 0.6f * side_sign(side), -0.8f }),
                           .share = share,
                           .palm = palm,
                           .cups = share,
                           .shuts = 0.8f * share };
    skeleton_reach(body, side, &goal);
}

/* The handle goes to and fro before her: she follows it with her hips, her back and her arms. */
static void pose_at_oar(const Aboard *aboard, const Boat *boat, const AboardPlace *place,
                        Stance *stance) {
    const float grips = aboard->grips;
    /* 1: pushed away from her .. -1 drawn to her */
    const float push = clampf(-aboard->side * boat->oar.sweep_rad / ABOARD_ASIDE_RAD - 1, -1.2f, 1.2f);
    const Vec2 ahead = { cosf(place->faces_rad), sinf(place->faces_rad) };
    stance->hips.x += ahead.x * SWAYS_M * push * grips;
    stance->hips.y += ahead.y * SWAYS_M * push * grips;
    stance->hips.z -= KNEES_M * grips;
    const float lean = lerpf(0.04f, LEAN_LEAST + LEAN_SWAYS * push, grips);
    stance->lean = vec2_scale(ahead, lean);
    /* her shoulders turn towards the peg behind her */
    stance->chest_rad = place->faces_rad - aboard->side * 0.22f * grips;
    const float bow_rad = boat->pose.heading_rad + aboard->looks_rad;
    const float off = remainderf(bow_rad - stance->chest_rad, TAU_F);
    stance->head_rad = stance->chest_rad + clampf(off, -1.15f, 1.15f) * grips;
    stance->bow = 0.06f;
}

void aboard_pose(const Aboard *aboard, const Boat *boat, const AboardPlace *place, HeroGait *gait) {
    if (!aboard_carries(aboard)) {
        return;
    }
    Skeleton *body = &gait->body;
    const Skeleton by_gait = *body;
    Stance stance = { .hips = { place->hips.x, place->hips.y, place->feet.z + HIP_HEIGHT_M - 0.045f },
                      .pelvis_rad = place->faces_rad,
                      .chest_rad = place->faces_rad,
                      .head_rad = place->faces_rad,
                      .bow = 0.12f };
    pose_at_oar(aboard, boat, place, &stance);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        stance.foot[side] = (StanceFoot){ .at = place->sole[side], .yaw_rad = place->faces_rad };
        const Vec2 beside = vec2_rot((Vec2){ 0.10f, 0.25f * side_sign(side) }, stance.chest_rad);
        const Vec3 hangs = { stance.hips.x + beside.x, stance.hips.y + beside.y,
                             stance.hips.z + 0.06f };
        stance.hand[side] = (StanceHand){ hangs, body_axes((Vec3){ 1, 0, 0 }, 0, 0) };
        stance.hand[side].axes.fwd = (Vec3){ 0, 0, -1 };
    }
    (void)stance_pose(&stance, &HER_BUILD, body);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 inwards = vec3_scale(body->chest.left, -side_sign(side));
        body->hand[side] = (HandShape){ inwards, 0.35f, 1, 0 };
        /* the hand next to the bow has the end of the handle */
        const bool is_outer = side_sign(side) == aboard->side;
        const float along_m = is_outer ? OAR_LOOM_M - 0.09f : OAR_LOOM_M - 0.43f;
        const Vec3 on_oar = boat_point(&boat->pose, boat_oar_point(&boat->oar, along_m));
        const Vec3 fingers = vec3_norm((Vec3){ body->chest.fwd.x, body->chest.fwd.y, 0.10f });
        hold(body, side, on_oar, fingers, (Vec3){ 0, 0, -1 }, smoothf(0, 1, aboard->grips));
    }
    const float left_s = way_s(aboard, boat) - aboard->time_s;
    const float is_mine = aboard->state == ABOARD_GETS_IN    ? smoothf(0, JOINS_S, aboard->time_s)
                          : aboard->state == ABOARD_GETS_OUT ? smoothf(0, JOINS_S, left_s)
                                                             : 1;
    if (is_mine < 1) {
        skeleton_come_from(body, &by_gait, is_mine);
    }
    for (int32_t side = 0; side < SIDE_COUNT; side++) { /* no step of hers is heard or seen */
        gait->foot[side].planted = false;
        gait->foot[side].path_vel = (Vec3){ 0, 0, 0 };
        gait->foot[side].ankle = body->joint[joint_of(JOINT_ANKLE, side)];
    }
}

void aboard_keep_out(const Boat *boat, Entity *walker) {
    if (!boat->is_there) {
        return;
    }
    const Vec2 at = boat_local(&boat->pose, (Vec2){ walker->pos.x, walker->pos.y });
    const Vec2 off = { at.x - clampf(at.x, BOAT_RIB[0].x + 0.4f, BOAT_RIB[BOAT_RIBS - 1].x - 0.3f),
                       at.y };
    const float far_m = vec2_len(off), near_m = HULL_HALF_M + walker->radius_m;
    if (far_m >= near_m || far_m == 0) {
        return;
    }
    const Vec2 out = vec2_rot(vec2_scale(off, 1 / far_m), boat->pose.heading_rad);
    const float into_mps = fminf(walker->vel.x * out.x + walker->vel.y * out.y, 0);
    walker->pos.x += out.x * (near_m - far_m);
    walker->pos.y += out.y * (near_m - far_m);
    walker->vel.x -= out.x * into_mps;
    walker->vel.y -= out.y * into_mps;
}
