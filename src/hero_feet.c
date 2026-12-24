#include "hero_feet.h"

#include <math.h>

#include "glide.h"
#include "physics_constants.h"

/* how much of its stance the foot is ahead of the hips; walking less than half because the leg is
 * longer at its end, with the heel up */
#define WALK_STANCE_AHEAD 0.33f
#define RUN_STANCE_AHEAD 0.28f

/* where the feet go: from the middle line, and the toes outwards */
#define STAND_HALF_WIDTH_M 0.065f
#define WALK_HALF_WIDTH_M 0.050f
#define RUN_HALF_WIDTH_M 0.025f
#define STAND_TOES_OUT_RAD 0.21f
#define WALK_TOES_OUT_RAD 0.10f
#define REST_FOOT_AHEAD_M 0.07f /* the eased left foot, when she stands */
#define AT_HOME_M 0.05f         /* a foot this near its place need not step to it ... */
#define AT_HOME_AHEAD_M 0.12f   /* ... nor one that is so much too far ahead or behind */
#define CREEP_ASIDE_M 0.12f     /* sideways too, as long as she moves at all ... */
#define CREEP_FROM_MPS 0.01f    /* ... which is this */
#define AT_HOME_RAD 0.35f
#define PUSH_MAX_M 0.22f /* a lean moves the feet this far at most against the hips */

/* the foot's roll on the ground: heel strike, flat, up on the ball */
#define HEEL_STRIKE_RAD 0.32f
#define FLAT_FROM 0.15f /* parts of the stance */
#define HEEL_RISES_FROM 0.50f
#define TOE_OFF_WALK_RAD 1.00f
#define TOE_OFF_RUN_RAD 1.25f
#define PITCH_MAX_RADPS 40.0f

/* through the air: the ankle's extra height over the straight way */
#define STEP_LIFT_M 0.03f
#define WALK_LIFT_M 0.035f
#define RUN_LIFT_S 0.035f /* metres per m/s: the faster she runs the more she folds her leg */
#define RUN_LIFT_MAX_M 0.20f
#define ARRIVAL_SHARE 0.35f /* of the body's speed the foot still has as it comes down */
#define FOOT_MAX_MPS 17.0f  /* a sprinter's swinging foot, over the ground */
#define SINK_MAX_M 0.14f    /* a foot that needs the hips lower than that is not waited for */
#define SINK_AHEAD_S 0.25f  /* so long before a foot comes down the hips start to sink for it */
#define SWING_MIN_S 0.07f   /* no foot is put down again sooner than this after it is lifted */
#define CATCH_S 0.15f       /* but so long is a whole swing of one that has to catch her */
#define TOES_STRAINED_RAD (-1.1f) /* no walk of its own puts a foot up on its ball like that */
#define OVERDUE_SWING 0.9f    /* so far on its way a foot comes down though its time has jumped */
#define LANDING_SINK_M 0.08f  /* a step is not longer than the leg reaches with the hips so low */
#define SET_DOWN_ROUNDS 3     /* on level ground one is enough */
#define SURE_REACH 0.99f      /* of the leg's, so that on a slope these are */
#define TOES_ROUNDS 6         /* halvings: to 1 degree */
#define TOES_LAST_RAD (-1.3f) /* the steepest a foot stands on its ball before it lets go */
#define LEG_REACH_M (0.9995f * (THIGH_M + SHANK_M))

#define SOLE_HOLDS_M 0.10f /* a step carries a foot that is no farther off its edge */
#define FOOT_RIM_M 0.15f
#define LEAP_M 0.12f /* a foot that would have to be set down farther off is not there yet */
#define FOOT_CLEARS_MPS 4.0f /* it is pulled up over an edge no faster */

/* how fast a foot in the air turns at most */
#define FOOT_TURN_MAX_RADPS 16.0f
#define SWING_REACH_M (0.99f * (THIGH_M + SHANK_M)) /* a leg in the air is not thrown straight */
#define HANG_EASE_S 0.15f /* feet of a jumper come under her in this time */
#define HANG_TUCK_M 0.16f
#define HANG_STAGGER_M 0.12f

typedef struct {
    Vec3 at, vel;
    float in_s;
} Arrival;

typedef struct { /* how a foot comes down */
    float pitch_rad, in_s;
} Strike;

static float foot_phase(const HeroGait *gait, int32_t side);
static float time_to_strike(const HeroGait *gait, const GaitStep *now, int32_t side);
static void touch_down(HeroGait *gait, const GaitStep *now, int32_t side);
static void roll_on_ground(HeroGait *gait, const GaitStep *now, int32_t side);
static bool keep_on_ground(HeroGait *gait, int32_t side);
static void lift(Foot *foot);
static void plant(Foot *foot, Vec3 sole);
static void swing_to_landing(HeroGait *gait, const GaitStep *now, int32_t side);
static void stay_above_ground(const GaitStep *now, Foot *foot, float was_m);
static void land(HeroGait *gait, const GaitStep *now, int32_t side, Strike strike);
static void feel_for_ground(HeroGait *gait, const GaitStep *now, int32_t side);
static void set_down(HeroGait *gait, const GaitStep *now, int32_t side, Vec2 at);
static void hang_in_air(HeroGait *gait, const GaitStep *now, int32_t side);
static float heading_down(const HeroGait *gait, const GaitStep *now, float in_s);
static Vec3 landing_place(const HeroGait *gait, const GaitStep *now, int32_t side);
static float way_to_rest(const HeroGait *gait, Vec2 vel);
static Vec2 way_in(const HeroGait *gait, const GaitStep *now, float in_s);
static Vec3 on_ground(const GaitStep *now, Vec2 at);
static Vec3 ground_near(const GaitStep *now, Vec2 at, float rim_m);
static float strike_pitch(const HeroGait *gait);
static Vec3 ankle_over(Vec3 sole, float heading_rad, float pitch_rad);
static Vec3 hip_in(const HeroGait *gait, const GaitStep *now, int32_t side, float in_s);
static float drop_to_reach(Vec3 hip, Vec3 ankle);
static float level_reach(float height_m);
static bool reaches(Vec3 hip, Vec3 ankle);
static Vec2 within(Vec2 middle, Vec2 at, float radius_m);
static void pull_into_reach(HeroGait *gait, int32_t side);
static void glide(Foot *foot, Arrival to, float dt_s);
static float lift_shape(float t);
static float smooth(float t);

void hero_foot_stand(HeroGait *gait, const GaitStep *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    foot->heading_rad = gait->heading_rad + side_sign(side) * STAND_TOES_OUT_RAD;
    plant(foot, landing_place(gait, now, side));
}

void hero_foot_step(HeroGait *gait, const GaitStep *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    if (!now->motion->grounded) {
        if (foot->planted) {
            lift(foot);
        }
        hang_in_air(gait, now, side);
        return;
    }
    if (gait->airborne) {
        touch_down(gait, now, side);
    }
    const float phase = foot_phase(gait, side);
    const bool stance_over = phase >= now->stride.duty;
    const bool may_stay = now->creeps && hero_foot_is_home(gait, now, side);
    foot->may_lift = foot->may_lift || !stance_over;
    const bool carries = gait->run < 0.5f && !gait->foot[1 - side].planted;
    if (foot->planted && stance_over && foot->may_lift && !may_stay && !carries) {
        lift(foot);
    }
    if (foot->planted) {
        roll_on_ground(gait, now, side);
    }
    if (!foot->planted) {
        swing_to_landing(gait, now, side);
    }
}

bool hero_foot_is_home(const HeroGait *gait, const GaitStep *now, int32_t side) {
    const Foot *foot = &gait->foot[side];
    HeroMotion stands = *now->motion; /* where it would belong if she stopped here and now */
    stands.vel = (Vec3){ 0, 0, 0 };
    GaitStep here = *now;
    here.motion = &stands;
    here.speed_mps = 0;
    Vec3 away = vec3_sub(landing_place(gait, &here, side), foot->sole);
    float turned = remainderf(foot->heading_rad - gait->heading_rad, TAU_F);
    const Vec2 fwd = { cosf(gait->heading_rad), sinf(gait->heading_rad) };
    const float ahead = (away.x * fwd.x + away.y * fwd.y) / AT_HOME_AHEAD_M;
    const float aside_m = now->speed_mps > CREEP_FROM_MPS ? CREEP_ASIDE_M : AT_HOME_M;
    const float aside = (away.y * fwd.x - away.x * fwd.y) / aside_m;
    return foot->planted && ahead * ahead + aside * aside < 1 &&
           fabsf(turned) < STAND_TOES_OUT_RAD + AT_HOME_RAD;
}

/* 0 as its heel strikes */
static float foot_phase(const HeroGait *gait, int32_t side) {
    float phase = gait->phase + (side == SIDE_LEFT ? 0 : 0.5f);
    return phase - floorf(phase);
}

/* 0 for one whose time has come while it was on its way. As its heel strikes; a foot that left the
 * ground late takes its time and is down after that. If it had to leave early, a runner's takes no
 * longer than any other step and is down before. A walker's waits for its turn, unless the other
 * foot is about to let go or has done so: then it catches her. */
static float time_to_strike(const HeroGait *gait, const GaitStep *now, int32_t side) {
    const Foot *foot = &gait->foot[side], *other = &gait->foot[1 - side];
    const float swing_left = 1 - foot->swing;
    if (foot->swing > OVERDUE_SWING && foot_phase(gait, side) < now->stride.duty) {
        return 0;
    }
    const float left_s = (1 - foot_phase(gait, side)) / now->stride.rate_hz;
    const float whole_s = (1 - now->stride.duty) / now->stride.rate_hz;
    const bool falls =
        other->planted ? other->pitch_rad < TOES_STRAINED_RAD : other->swing <= foot->swing;
    if (falls && gait->run < 0.5f) {
        return fminf(left_s, swing_left * CATCH_S);
    }
    const float longest_s = gait->run < 0.5f ? left_s : swing_left * whole_s;
    return fmaxf(fminf(left_s, longest_s), swing_left * SWING_MIN_S);
}

Side hero_leading_side(const HeroGait *gait) {
    return fabsf(remainderf(gait->phase, 1)) < 0.25f ? SIDE_LEFT : SIDE_RIGHT;
}

/* Out of a jump on the spot both feet come down. On the move only the one that is ahead does, and
 * the other swings on through: with both down she would be dragged along by her body. */
static void touch_down(HeroGait *gait, const GaitStep *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    lift(foot);
    if (now->speed_mps < HERO_STILL_MPS || side == (int32_t)hero_leading_side(gait)) {
        set_down(gait, now, side, (Vec2){ foot->ankle.x, foot->ankle.y });
    }
}

/* The heel comes down, the sole lies flat, the heel comes up over the ball: the point the foot
 * turns on is still, so nothing slides. */
static void roll_on_ground(HeroGait *gait, const GaitStep *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    const float part = foot_phase(gait, side) / now->stride.duty;
    float pitch = 0;
    if (part < FLAT_FROM) {
        pitch = strike_pitch(gait) * (1 - part / FLAT_FROM);
    } else if (part > HEEL_RISES_FROM) {
        float rise = fminf((part - HEEL_RISES_FROM) / (1 - HEEL_RISES_FROM), 1);
        pitch = -lerpf(TOE_OFF_WALK_RAD, TOE_OFF_RUN_RAD, gait->run) * gait->vigour * rise * rise;
    }
    const float most = PITCH_MAX_RADPS * now->dt_s;
    const Foot before = *foot;
    foot->pitch_rad += clampf(pitch - foot->pitch_rad, -most, most);
    foot->ankle = ankle_over(foot->sole, foot->heading_rad, foot->pitch_rad);
    if (keep_on_ground(gait, side)) {
        foot->path_vel = vec3_scale(vec3_sub(foot->ankle, before.ankle), 1 / now->dt_s);
    } else {
        if (gait->run < 0.5f) { /* a walker's goes on from where it was, up on its ball */
            *foot = before;
        } else {
            foot->path_vel = vec3_scale(vec3_sub(foot->ankle, before.ankle), 1 / now->dt_s);
        }
        lift(foot);
    }
}

/* A foot left behind goes up on its ball, as far as its leg needs. False when that is not enough:
 * then it has to leave the ground. */
static bool keep_on_ground(HeroGait *gait, int32_t side) {
    Foot *foot = &gait->foot[side];
    const Vec3 hip = hero_pose_hip(&gait->body, side);
    if (reaches(hip, foot->ankle)) {
        return true;
    }
    float flat = fminf(foot->pitch_rad, 0), steep = TOES_LAST_RAD;
    if (!reaches(hip, ankle_over(foot->sole, foot->heading_rad, steep))) {
        return false;
    }
    for (int32_t i = 0; i < TOES_ROUNDS; i++) {
        const float middle = (flat + steep) / 2;
        const bool enough = reaches(hip, ankle_over(foot->sole, foot->heading_rad, middle));
        *(enough ? &steep : &flat) = middle;
    }
    foot->pitch_rad = steep;
    foot->ankle = ankle_over(foot->sole, foot->heading_rad, foot->pitch_rad);
    return true;
}

/* goes on with the speed the ankle has from the roll over the ball */
static void lift(Foot *foot) {
    foot->planted = foot->may_lift = false;
    foot->path = foot->ankle;
    foot->path_acc = (Vec3){ 0 };
    foot->swing = 0;
    foot->lift_pitch_rad = foot->pitch_rad;
}

/* its stance may begin a moment later; it stays until that is over */
static void plant(Foot *foot, Vec3 sole) {
    foot->planted = true;
    foot->may_lift = false;
    foot->sole = sole;
    foot->ankle = ankle_over(sole, foot->heading_rad, foot->pitch_rad);
    foot->path_vel = (Vec3){ 0 };
}

/* The landing place is worked out anew in every step, from how she moves now, and the smoothest
 * way there from where the ankle is and how it moves: she can stop or turn in mid step. */
static void swing_to_landing(HeroGait *gait, const GaitStep *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    const float left_s = time_to_strike(gait, now, side);
    const float toes_out =
        lerpf(lerpf(STAND_TOES_OUT_RAD, WALK_TOES_OUT_RAD, gait->vigour), 0, gait->run);
    const float heading = heading_down(gait, now, left_s) + side_sign(side) * toes_out;
    const float share = fminf(now->dt_s / fmaxf(left_s, 1e-6f), 1);
    const float most = FOOT_TURN_MAX_RADPS * now->dt_s;
    foot->heading_rad +=
        clampf(remainderf(heading - foot->heading_rad, TAU_F) * share, -most, most);
    if (left_s <= now->dt_s) {
        land(gait, now, side, (Strike){ strike_pitch(gait), left_s });
        return;
    }
    foot->swing += (1 - foot->swing) * share;
    const Vec3 sole = landing_place(gait, now, side), vel = now->motion->vel;
    Vec3 landing = ankle_over(sole, heading, strike_pitch(gait));
    Vec3 arrival = { vel.x * ARRIVAL_SHARE, vel.y * ARRIVAL_SHARE, 0 };
    glide(foot, (Arrival){ .at = landing, .vel = arrival, .in_s = left_s }, now->dt_s);
    foot->pitch_rad = lerpf(foot->lift_pitch_rad, strike_pitch(gait),
                            smooth(foot->swing / lerpf(0.7f, 0.95f, gait->run)));
    const float lift_m = lerpf(lerpf(STEP_LIFT_M, WALK_LIFT_M, gait->vigour),
                               fminf(RUN_LIFT_S * now->speed_mps, RUN_LIFT_MAX_M), gait->run);
    const float was_m = foot->ankle.z;
    foot->ankle = foot->path;
    foot->ankle.z += lift_m * lift_shape(foot->swing);
    stay_above_ground(now, foot, was_m);
    pull_into_reach(gait, side);
}

/* was_m: how high the ankle was a step ago. The side of a step does not throw it up at once. */
static void stay_above_ground(const GaitStep *now, Foot *foot, float was_m) {
    const Vec2 at = { foot->ankle.x, foot->ankle.y };
    const float over_m = ankle_over((Vec3){ 0, 0, 0 }, 0, foot->pitch_rad).z;
    const float top_m = ground_near(now, at, FOOT_RIM_M).z + over_m;
    const float earth_m = now->motion->grounded && now->around->colliders
                              ? terrain_height(now->around->terrain, at.x, at.y) + over_m
                              : top_m;
    const float most_m = fmaxf(was_m + FOOT_CLEARS_MPS * now->dt_s, earth_m);
    foot->ankle.z = fmaxf(foot->ankle.z, fminf(top_m, most_m));
}

/* Down where its way has led it: the place it was meant for may have changed with her speed in this
 * very step, and a foot does not leap. */
static void land(HeroGait *gait, const GaitStep *now, int32_t side, Strike strike) {
    Foot *foot = &gait->foot[side];
    const Foot before = *foot;
    foot->pitch_rad = strike.pitch_rad;
    const Vec3 ankle = vec3_add(foot->path, vec3_scale(foot->path_vel, strike.in_s));
    set_down(gait, now, side, (Vec2){ ankle.x, ankle.y });
    if (now->around->colliders &&
        (!foot->planted || vec3_len(vec3_sub(foot->ankle, before.ankle)) > LEAP_M)) {
        *foot = before;
        feel_for_ground(gait, now, side);
    }
}

/* Off a step the ground is lower than her leg reaches: the foot goes on with her, on its way down
 * there, until it does. */
static void feel_for_ground(HeroGait *gait, const GaitStep *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    const Vec3 vel = { now->motion->vel.x, now->motion->vel.y, 0 };
    const Vec3 sole = landing_place(gait, now, side);
    const Vec3 at = ankle_over(sole, foot->heading_rad, foot->pitch_rad);
    const float was_m = foot->ankle.z;
    glide(foot, (Arrival){ .at = at, .vel = vel, .in_s = SWING_MIN_S }, now->dt_s);
    foot->ankle = foot->path;
    stay_above_ground(now, foot, was_m);
    pull_into_reach(gait, side);
}

/* As near to `at` as the leg reaches from where the hips are. Where there is no ground within reach
 * the foot waits over it for the hips, which are on their way down for it. */
static void set_down(HeroGait *gait, const GaitStep *now, int32_t side, Vec2 at) {
    Foot *foot = &gait->foot[side];
    const Vec3 hip = hero_pose_hip(&gait->body, side);
    const Vec3 over = ankle_over((Vec3){ 0, 0, 0 }, foot->heading_rad, foot->pitch_rad);
    Vec3 sole = on_ground(now, (Vec2){ at.x - over.x, at.y - over.y });
    for (int32_t i = 0; i < SET_DOWN_ROUNDS && !reaches(hip, vec3_add(sole, over)); i++) {
        const float reach_m = SURE_REACH * level_reach(hip.z - sole.z - over.z);
        at = within((Vec2){ hip.x, hip.y }, at, reach_m);
        sole = on_ground(now, (Vec2){ at.x - over.x, at.y - over.y });
    }
    if (reaches(hip, vec3_add(sole, over))) {
        plant(foot, sole);
    } else {
        pull_into_reach(gait, side);
    }
}

/* in a jump or a fall: under her, one a little ahead, tucked up as far as there is room */
static void hang_in_air(HeroGait *gait, const GaitStep *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    const Vec3 pos = now->motion->pos, vel = now->motion->vel;
    const float room_m = fmaxf(pos.z - terrain_height(now->around->terrain, pos.x, pos.y), 0);
    const Vec2 fwd = { cosf(gait->heading_rad), sinf(gait->heading_rad) };
    const float ahead_m =
        side == (int32_t)hero_leading_side(gait) ? HANG_STAGGER_M : -HANG_STAGGER_M;
    const float aside_m = side_sign(side) * STAND_HALF_WIDTH_M;
    Vec3 place = { pos.x + fwd.x * ahead_m - fwd.y * aside_m,
                   pos.y + fwd.y * ahead_m + fwd.x * aside_m,
                   pos.z + ANKLE_HEIGHT_M + fminf(room_m, HANG_TUCK_M) };
    place = vec3_add(place, vec3_scale(vel, HANG_EASE_S));
    glide(foot, (Arrival){ .at = place, .vel = vel, .in_s = HANG_EASE_S }, now->dt_s);
    foot->pitch_rad =
        lerpf(foot->pitch_rad, -fminf(room_m, 0.5f), 1 - expf(-now->dt_s / HANG_EASE_S));
    const float was_m = foot->ankle.z;
    foot->ankle = foot->path;
    stay_above_ground(now, foot, was_m);
    pull_into_reach(gait, side);
}

/* Where she will be turned to in the middle of the time that a foot which comes down in in_s
 * stays: it steps ahead of the turn, or it would point backwards at the end of it. */
static float heading_down(const HeroGait *gait, const GaitStep *now, float in_s) {
    const float then_s = in_s + 0.5f * now->stride.duty / now->stride.rate_hz;
    const float most = fabsf(remainderf(gait->facing_rad - gait->heading_rad, TAU_F));
    return gait->heading_rad + clampf(now->motion->turn_radps * then_s, -most, most);
}

/* The point under the ankle where the foot comes down: from where the body will be then, ahead by
 * the first part of its stance; and against the way she pushes, because to speed up she must lean
 * ahead of her feet: h a / g is where the ground's push goes through her centre of mass. */
static Vec3 landing_place(const HeroGait *gait, const GaitStep *now, int32_t side) {
    const HeroMotion *m = now->motion;
    const float swing_s = time_to_strike(gait, now, side);
    const float ahead_s = lerpf(WALK_STANCE_AHEAD, RUN_STANCE_AHEAD, gait->run) * now->stride.duty /
                          now->stride.rate_hz;
    const Vec2 vel = { m->vel.x, m->vel.y };
    Vec2 push = vec2_scale(gait->accel, HIP_HEIGHT_M / GRAVITY_MPS2);
    const float push_m = vec2_len(push);
    push = push_m > PUSH_MAX_M ? vec2_scale(push, PUSH_MAX_M / push_m) : push;
    Vec2 ahead = vec2_sub(way_in(gait, now, swing_s + ahead_s), push);
    const float ahead_m = vec2_len(ahead), rest_m = way_to_rest(gait, vel);
    ahead = ahead_m > rest_m ? vec2_scale(ahead, rest_m / ahead_m) : ahead;
    Vec2 at = { m->pos.x + ahead.x, m->pos.y + ahead.y };
    const float rest = 1 - gait->vigour;
    const float aside_m =
        side_sign(side) * lerpf(lerpf(STAND_HALF_WIDTH_M, WALK_HALF_WIDTH_M, gait->vigour),
                                RUN_HALF_WIDTH_M, gait->run);
    const float eased_m = side == SIDE_LEFT ? REST_FOOT_AHEAD_M * rest : 0;
    const float stagger_m = eased_m - side_sign(side) * 0.5f * gait->stance.split_m * rest;
    const float heading = heading_down(gait, now, swing_s);
    const Vec2 fwd = { cosf(heading), sinf(heading) };
    at.x += fwd.x * stagger_m - fwd.y * aside_m;
    at.y += fwd.y * stagger_m + fwd.x * aside_m;
    /* no further from the hip, as it will be then, than the leg reaches with the hips sunk a bit */
    const Vec3 hip = hip_in(gait, now, side, swing_s), ground = on_ground(now, at);
    const float height_m = hip.z - ground.z - ANKLE_HEIGHT_M - LANDING_SINK_M;
    return on_ground(now, within((Vec2){ hip.x, hip.y }, at, level_reach(height_m)));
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

static Vec3 on_ground(const GaitStep *now, Vec2 at) {
    return ground_near(now, at, 0);
}

/* The terrain, or the thing on it that carries a foot there. A foot on its way comes up over the
 * rim before the edge. */
static Vec3 ground_near(const GaitStep *now, Vec2 at, float rim_m) {
    const Terrain *t = now->around->terrain;
    const Vec3 pos = now->motion->pos;
    const float ground_m = terrain_height(t, at.x, at.y), under_m = terrain_height(t, pos.x, pos.y);
    if (!now->motion->grounded || !now->around->colliders) { /* at her own height, wherever */
        return (Vec3){ at.x, at.y, pos.z + ground_m - under_m };
    }
    const TopQuery query = { at, SOLE_HOLDS_M, rim_m, pos.z, pos.z + HERO_STEP_M };
    return (Vec3){ at.x, at.y, fmaxf(ground_m, top_under_m(now->around->colliders, &query)) };
}

/* a runner of her pace lands on the middle of the foot, a walker on the heel */
static float strike_pitch(const HeroGait *gait) {
    return HEEL_STRIKE_RAD * gait->vigour * (1 - gait->run);
}

/* Toes up, the foot turns on its heel; heel up, on its ball. */
static Vec3 ankle_over(Vec3 sole, float heading_rad, float pitch_rad) {
    const float pivot_m = pitch_rad > 0 ? -HEEL_BACK_M : BALL_AHEAD_M;
    const float c = cosf(pitch_rad), s = sinf(pitch_rad);
    const float ahead_m = pivot_m - pivot_m * c - ANKLE_HEIGHT_M * s;
    return (Vec3){ sole.x + cosf(heading_rad) * ahead_m, sole.y + sinf(heading_rad) * ahead_m,
                   sole.z - pivot_m * s + ANKLE_HEIGHT_M * c };
}

bool hero_foot_is_behind(const HeroGait *gait, int32_t side) {
    const Foot *foot = &gait->foot[side];
    const Vec3 leg = vec3_sub(foot->sole, hero_pose_hip(&gait->body, side));
    return leg.x * cosf(foot->heading_rad) + leg.y * sinf(foot->heading_rad) < 0;
}

float hero_foot_sink_wanted(const HeroGait *gait, const GaitStep *now, int32_t side) {
    const Foot *foot = &gait->foot[side];
    Vec3 hip = hero_pose_hip(&gait->body, side), ankle;
    if (!now->motion->grounded) {
        return 0;
    }
    if (foot->planted) {
        ankle = ankle_over(foot->sole, foot->heading_rad,
                           hero_foot_is_behind(gait, side) ? TOES_LAST_RAD : 0);
    } else {
        const float left_s = time_to_strike(gait, now, side);
        if (left_s > SINK_AHEAD_S) {
            return 0;
        }
        ankle = ankle_over(landing_place(gait, now, side), gait->heading_rad, 0);
        hip = hip_in(gait, now, side, left_s);
    }
    const float needed_m = drop_to_reach(hip, ankle);
    return needed_m > SINK_MAX_M ? 0 : fmaxf(needed_m, 0);
}

/* where the hip will be if she goes on like this, before it sinks */
static Vec3 hip_in(const HeroGait *gait, const GaitStep *now, int32_t side, float in_s) {
    const Vec3 hip = hero_pose_hip(&gait->body, side);
    const Vec2 way = way_in(gait, now, in_s);
    const float then = gait->phase + now->stride.rate_hz * in_s;
    const float rise_m = hero_pose_hip_height(gait, now->posture, then) -
                         hero_pose_hip_height(gait, now->posture, gait->phase);
    return (Vec3){ hip.x + way.x, hip.y + way.y, hip.z + rise_m };
}

/* how much lower the hip has to be; infinite when the ankle is further away than the leg is long */
static float drop_to_reach(Vec3 hip, Vec3 ankle) {
    const Vec3 leg = vec3_sub(hip, ankle);
    const float room_sq = LEG_REACH_M * LEG_REACH_M - leg.x * leg.x - leg.y * leg.y;
    return room_sq < 0 ? INFINITY : leg.z - sqrtf(room_sq);
}

/* how far to the side of a hip so high above it an ankle can be */
static float level_reach(float height_m) {
    return sqrtf(fmaxf(LEG_REACH_M * LEG_REACH_M - height_m * height_m, 0));
}

static bool reaches(Vec3 hip, Vec3 ankle) {
    const Vec3 leg = vec3_sub(ankle, hip);
    const float slack = 1 + 1e-5f; /* set down at the very end of the reach is within it */
    return vec3_dot(leg, leg) <= LEG_REACH_M * LEG_REACH_M * slack;
}

static Vec2 within(Vec2 middle, Vec2 at, float radius_m) {
    const Vec2 away = vec2_sub(at, middle);
    const float away_m = vec2_len(away);
    return away_m <= radius_m ? at : vec2_add(middle, vec2_scale(away, radius_m / away_m));
}

static void pull_into_reach(HeroGait *gait, int32_t side) {
    Foot *foot = &gait->foot[side];
    const Vec3 hip = hero_pose_hip(&gait->body, side);
    const Vec3 leg = vec3_sub(foot->ankle, hip);
    const float reach_m = vec3_len(leg);
    if (!foot->planted && reach_m > SWING_REACH_M) {
        const Vec3 back = vec3_scale(leg, SWING_REACH_M / reach_m - 1);
        foot->ankle = vec3_add(foot->ankle, back);
        foot->path = vec3_add(foot->path, back); /* it goes on from there */
    }
}

/* One step along the way of least jerk from where the ankle is, and how it moves, to the arrival,
 * worked out anew each step. */
static void glide(Foot *foot, Arrival to, float dt_s) {
    const float t = to.in_s, part = fminf(dt_s / t, 1);
    /* time in units of t: speeds are metres per t */
    const Vec3 v = vec3_scale(foot->path_vel, t), a = vec3_scale(foot->path_acc, t * t);
    const Vec3 end_v = vec3_scale(to.vel, t);
    Glide x = glide_axis((Glide){ foot->path.x, v.x, a.x }, to.at.x, end_v.x, part);
    Glide y = glide_axis((Glide){ foot->path.y, v.y, a.y }, to.at.y, end_v.y, part);
    Glide z = glide_axis((Glide){ foot->path.z, v.z, a.z }, to.at.z, end_v.z, part);
    const Vec3 way = vec3_sub((Vec3){ x.at, y.at, z.at }, foot->path);
    const float speed_mps = vec3_len(way) / dt_s;
    foot->path = vec3_add(foot->path, vec3_scale(way, fminf(1, FOOT_MAX_MPS / speed_mps)));
    foot->path_vel = vec3_scale((Vec3){ x.vel, y.vel, z.vel }, 1 / t);
    foot->path_acc = vec3_scale((Vec3){ x.acc, y.acc, z.acc }, 1 / (t * t));
}

/* 0 at both ends, 1 at two fifths of the way: a foot rises faster than it comes down */
static float lift_shape(float t) {
    const float rest = 1 - t;
    return t * t * rest * rest * rest * (3125 / 108.0f);
}

/* 0 to 1 with level ends */
static float smooth(float t) {
    t = clampf(t, 0, 1);
    return t * t * (3 - 2 * t);
}
