/* fight_down: he falls or is hurled down, and may get up again; what his sword does meanwhile. */
#include <string.h>

#include "fighter_parts.h"
#include "physics_constants.h"

#define SWORD_GOES_WITH 0.8f /* of the speed he is hurled with */
#define LOOSE_RADPS 30.0f    /* the grip of one hand in a fall */
#define LOOSE_MPS2 260.0f
#define RESTS_BELOW_M 0.4f /* over his hips */
#define RESTS_FROM_S 0.4f
#define RESTS_PER_S 2.5f
#define TAKES_HILT_S 0.25f
#define RISEN_TO_GUARD_S 0.5f

static void rises(Fighter *f, const Terrain *terrain, float dt_s);
static KatanaPose pose_he_rises_to(Fighter *f, const Terrain *terrain, Vec2 at, Skeleton *out_body);
static void sword_rises(Fighter *f, const KatanaPose *to, bool goes_on, float dt_s);
static void stands_again(Fighter *f, Vec2 at);
static void rises_beside(Fighter *f, const Fight *fight);
static void goes_on_falling(Fighter *f, const Terrain *terrain, float dt_s);
static void hand_keeps_it(Fighter *f, float dt_s);

static Vec3 palm_of(const Fighter *f) {
    const Vec3 *joint = f->body.joint;
    return vec3_lerp(joint[JOINT_WRIST + SIDE_RIGHT], joint[JOINT_HAND + SIDE_RIGHT], 0.5f);
}

void fight_throw(Fight *fight, int32_t who, Vec3 mps, Vec3 radps) {
    Fighter *f = &fight->all[who];
    f->phase = PHASE_FALLS;
    f->phase_s = 0;
    f->pressed = false;
    f->grip[SIDE_LEFT] = 0; /* one hand flies loose, whatever the other holds */
    fall_throw(&f->fall, &f->body, mps, radps, &f->make.build, fight_fall_seed(fight, who));
    f->sword.vel_mps = vec3_add(f->sword.vel_mps, vec3_scale(mps, SWORD_GOES_WITH));
}

void fight_rise(Fight *fight, int32_t who, const Terrain *terrain, float lasts_s) {
    Fighter *f = &fight->all[who];
    if (f->phase != PHASE_FALLS || f->rises) {
        return;
    }
    const Vec3 lies = f->body.joint[JOINT_PELVIS];
    const Vec3 hilt =
        vec3_sub(f->sword.pose.guard, vec3_scale(f->sword.pose.axes.fwd, HANDS_BACK_M));
    /* one that sticks beside him he draws out as he gets up */
    const bool has = f->sword.where == SWORD_IN_HANDS || f->sword.where == SWORD_LIES;
    rise_begin(&f->rise, &f->body, &f->make.build, terrain_height(terrain, lies.x, lies.y),
               has ? &hilt : NULL, lasts_s);
    if (has && !f->rise.takes_hilt) { /* out of his reach: it stays where it lies */
        fighter_put_sword(f, SWORD_LIES);
        f->grip[SIDE_LEFT] = f->grip[SIDE_RIGHT] = 0;
    }
    f->rises = true;
    f->risen_with = f->risen_share = 0;
    f->poise = 1;
    f->fell = false;
}

void fighter_falls(Fight *fight, int32_t which, const Terrain *terrain, float dt_s) {
    Fighter *f = &fight->all[which];
    /* where he was is of the whole step, not of this part */
    Vec3 prev[JOINT_COUNT];
    const BodyAxes head_prev = f->body.head_prev;
    memcpy(prev, f->body.prev, sizeof prev);
    if (f->rises) {
        rises_beside(f, fight);
        rises(f, terrain, dt_s);
    } else {
        goes_on_falling(f, terrain, dt_s);
    }
    memcpy(f->body.prev, prev, sizeof prev);
    f->body.head_prev = head_prev;
}

static void goes_on_falling(Fighter *f, const Terrain *terrain, float dt_s) {
    const Vec3 hips = f->body.joint[JOINT_PELVIS];
    fall_step(&f->fall, &f->body, terrain_height(terrain, hips.x, hips.y), dt_s);
    if (f->fall.hit_mps > f->lands_mps) { /* of all parts of the step the hardest */
        f->lands_mps = f->fall.hit_mps;
        f->lands = f->fall.hit;
    }
    f->hips = f->body.joint[JOINT_PELVIS];
}

/* ---- he gets up ---- */

/* He gets up beside whoever stands there, not into him. */
static void rises_beside(Fighter *f, const Fight *fight) {
    for (int32_t k = 0; k < fight->count; k++) {
        const Fighter *o = &fight->all[k];
        const Vec2 at = rise_place(&f->rise), way = { at.x - o->hips.x, at.y - o->hips.y };
        const float far_m = vec2_len(way), lacks_m = BODIES_APART_M - far_m;
        if (o != f && o->phase != PHASE_FALLS && lacks_m > 0) {
            f->rise.pelvis.x += APART_SHARE * lacks_m * way.x / fmaxf(far_m, 1e-4f);
            f->rise.pelvis.y += APART_SHARE * lacks_m * way.y / fmaxf(far_m, 1e-4f);
        }
    }
}

static void rises(Fighter *f, const Terrain *terrain, float dt_s) {
    const Vec2 at = rise_place(&f->rise);
    Skeleton stands;
    const KatanaPose there = pose_he_rises_to(f, terrain, at, &stands);
    const bool goes_on = rise_step(&f->rise, &stands, &f->body, dt_s);
    if (rise_has_hilt(&f->rise)) {
        if (f->sword.where != SWORD_IN_HANDS) {
            fighter_put_sword(f, SWORD_IN_HANDS);
            f->grip[SIDE_RIGHT] = 1;
        }
        sword_rises(f, &there, goes_on, dt_s);
    }
    if (!goes_on) {
        stands_again(f, at);
    }
}

/* On guard over the foot he sets first: feet and trunk of `f` are there from now on, his joints,
 * his hips and his sword stay. Returns the sword of that pose. */
static KatanaPose pose_he_rises_to(Fighter *f, const Terrain *terrain, Vec2 at,
                                   Skeleton *out_body) {
    const Skeleton lies = f->body;
    const KatanaPose has = f->sword.pose;
    f->hips = hips_over(f, terrain, at);
    f->hips_mps = (Vec3){ 0, 0, 0 };
    f->lean = f->lean_ps = (Vec2){ 0, 0 };
    f->wants = f->rests = move_posture(f->wish.posture);
    f->chest_rad = f->wants.chest_rad;
    f->chest_radps = f->face_radps = 0;
    fight_feet_begin(f->foot, &f->make.build, terrain, at, f->face_rad);
    fighter_pose_body(f);
    f->sword.pose = fighter_in_world(f, &f->wants); /* where the hands will be */
    fighter_pose_body(f);
    *out_body = f->body;
    const KatanaPose there = f->sword.pose;
    f->sword.pose = has;
    f->body = lies;
    f->hips = lies.joint[JOINT_PELVIS];
    return there;
}

/* It goes with his right hand, and turns as he gets up: of the turn that is left so much as of the
 * way up that is left, so both end together. */
static void sword_rises(Fighter *f, const KatanaPose *to, bool goes_on, float dt_s) {
    const KatanaPose has = f->sword.pose;
    f->risen_with = goes_on ? f->risen_with + dt_s : 1;
    const float takes = fminf(f->risen_with / TAKES_HILT_S, 1);
    const float share = rise_share(&f->rise), left = 1 - f->risen_share;
    const float turns = left > 1e-4f ? clampf((share - f->risen_share) / left, 0, 1) : 1;
    f->risen_share = share;
    f->sword.pose.axes = body_axes_from(vec3_lerp(has.axes.left, to->axes.left, turns),
                                        vec3_lerp(has.axes.up, to->axes.up, turns));
    const Vec3 held = vec3_add(palm_of(f), vec3_scale(f->sword.pose.axes.fwd, STANCE_RIGHT_GRIP_M));
    f->sword.pose.guard = vec3_lerp(has.guard, held, takes);
}

/* and the sword goes on into his guard */
static void stands_again(Fighter *f, Vec2 at) {
    f->rises = false;
    f->hips = (Vec3){ at.x, at.y, f->body.joint[JOINT_PELVIS].z };
    f->phase = f->sword.where == SWORD_IN_HANDS ? PHASE_RECOVER : PHASE_GUARD;
    f->move = MOVE_NONE;
    f->from = fighter_in_his_frame(f, &f->sword.pose);
    f->from.hips_rad = f->wants.hips_rad;
    f->from.chest_rad = f->wants.chest_rad;
    f->phase_s = 0;
    f->phase_long_s = RISEN_TO_GUARD_S;
    f->wants_was = f->sword.pose;
}

/* ---- his sword, as he falls ---- */

/* Its weight pulls at its middle, ahead of the guard that its place is counted from. */
void fighter_sword_drops(Fighter *f, float dt_s) {
    FighterSword *sword = &f->sword;
    if (f->rises && rise_has_hilt(&f->rise)) {
        sword->vel_mps = sword->spin_radps = (Vec3){ 0, 0, 0 };
        return;
    }
    const Vec3 middle =
        vec3_scale(sword->pose.axes.fwd, 0.5f * f->make.blade_m - 0.5f * f->make.hilt_m);
    const Vec3 pull = { 0, 0, -GRAVITY_MPS2 * dt_s };
    const float turn = fighter_sword_kg(f) / fighter_sword_turn_kgm2(f);
    sword->vel_mps = vec3_add(sword->vel_mps, pull);
    sword->spin_radps =
        vec3_add(sword->spin_radps, vec3_scale(vec3_cross(middle, pull), 0.5f * turn));
    if (f->fall.is_thrown) {
        hand_keeps_it(f, dt_s);
    }
    if (sword->pose.guard.z < f->hips.z + RESTS_BELOW_M &&
        f->phase_s > RESTS_FROM_S) { /* it comes to rest */
        const float stays = 1 - fminf(RESTS_PER_S * dt_s, 1);
        sword->vel_mps = vec3_scale(sword->vel_mps, stays);
        sword->spin_radps = vec3_scale(sword->spin_radps, stays);
    }
}

/* He does not let go of it: one hand, as hard as that can. */
static void hand_keeps_it(Fighter *f, float dt_s) {
    FighterSword *sword = &f->sword;
    const Vec3 hilt =
        vec3_sub(sword->pose.guard, vec3_scale(sword->pose.axes.fwd, STANCE_RIGHT_GRIP_M));
    const Vec3 to = vec3_sub(palm_of(f), hilt);
    const Vec3 follows = vec3_sub(vec3_scale(to, LOOSE_RADPS), sword->vel_mps);
    sword->vel_mps = vec3_add(
        sword->vel_mps, no_more_than(vec3_scale(follows, LOOSE_RADPS * dt_s), LOOSE_MPS2 * dt_s));
}
