#include "hero_feet.h"

#include <math.h>

#include "foot_landing.h"
#include "glide.h"
#include "physics_constants.h"

/* the toes point outwards */
#define STAND_TOES_OUT_RAD 0.21f
#define WALK_TOES_OUT_RAD 0.10f
#define AT_HOME_M 0.05f       /* a foot this near its place need not step to it ... */
#define AT_HOME_AHEAD_M 0.12f /* ... nor one that is so much too far ahead or behind */
#define CREEP_ASIDE_M 0.12f   /* sideways too, as long as she moves at all ... */
#define CREEP_FROM_MPS 0.01f  /* ... which is this */
#define AT_HOME_RAD 0.35f

/* the foot's roll on the ground: heel strike, flat, up on the ball */
#define HEEL_STRIKE_RAD 0.32f
#define SLIDES 0.25f    /* on guard */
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
#define KICKS_FULL_MPS 3.0f /* from here on a heel comes up as far as recorded */
#define SNOW_LIFTS 1.15f      /* of its depth: more than 1, because the toes hang */
#define SNOW_LIFT_MAX_M 0.20f /* through deeper snow the feet plough */
#define OUT_OF_SNOW_BY 0.32f  /* parts of the swing: up steeply, and down again */
#define INTO_SNOW_FROM 0.68f
#define ARRIVAL_SHARE 0.35f   /* of the body's speed the foot still has as it comes down */
#define FOOT_MAX_MPS 17.0f    /* a sprinter's swinging foot, over the ground */
#define SINK_MAX_M 0.14f      /* a foot that needs the hips lower than that is not waited for */
#define SINK_AHEAD_S 0.25f    /* so long before a foot comes down the hips start to sink for it */
#define SET_DOWN_ROUNDS 3     /* on level ground one is enough */
#define SURE_REACH 0.99f      /* of the leg's, so that on a slope these are */
#define TOES_ROUNDS 6         /* halvings: to 1 degree */
#define TOES_LAST_RAD (-1.3f) /* the steepest a foot stands on its ball before it lets go */

#define FOOT_RIM_M 0.15f
#define FOOT_CLEARS_MPS 4.0f /* it is pulled up over an edge no faster */

/* how fast a foot in the air turns at most */
#define FOOT_TURN_MAX_RADPS 16.0f
#define SWING_REACH 0.99f /* of thigh and shank: a leg in the air is not thrown straight */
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

static void touch_down(HeroGait *gait, const GaitStep *now, int32_t side);
static void roll_on_ground(HeroGait *gait, const GaitStep *now, int32_t side);
static bool keep_on_ground(HeroGait *gait, int32_t side);
static void lift(Foot *foot);
static void plant(const BodyBuild *build, Foot *foot, Vec3 sole);
static void swing_to_landing(HeroGait *gait, const GaitStep *now, int32_t side);
static void stay_above_ground(const BodyBuild *build, const GaitStep *now, Foot *foot, float was_m);
static void land(HeroGait *gait, const GaitStep *now, int32_t side, Strike strike);
static void feel_for_ground(HeroGait *gait, const GaitStep *now, int32_t side);
static void set_down(HeroGait *gait, const GaitStep *now, int32_t side, Vec2 at);
static void hang_in_air(HeroGait *gait, const GaitStep *now, int32_t side);
static float strike_pitch(const HeroGait *gait);
static float glides(const HeroGait *gait);
static float run_lift_m(const HeroGait *gait, float speed_mps);
static Vec3 ankle_over(const BodyBuild *build, Vec3 sole, float heading_rad, float pitch_rad);
static float drop_to_reach(const BodyBuild *build, Vec3 hip, Vec3 ankle);
static bool reaches(const BodyBuild *build, Vec3 hip, Vec3 ankle);
static void pull_into_reach(HeroGait *gait, int32_t side);
static void glide(Foot *foot, Arrival to, float dt_s);
static float lift_shape(float t);
static float over_snow(const HeroGait *gait, float t);
static float smooth(float t);

void hero_foot_stand(HeroGait *gait, const GaitStep *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    foot->heading_rad = gait->heading_rad + side_sign(side) * STAND_TOES_OUT_RAD;
    plant(gait->build, foot, foot_landing_place(gait, now, side));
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
    const float phase = foot_landing_phase(gait, side);
    const bool stance_over = phase >= now->stride.duty;
    const bool may_stay =
        gait->stance.stands_fast || (now->creeps && hero_foot_is_home(gait, now, side));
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
    Vec3 away = vec3_sub(foot_landing_place(gait, &here, side), foot->sole);
    float turned = remainderf(foot->heading_rad - gait->heading_rad, TAU_F);
    const Vec2 fwd = { cosf(gait->heading_rad), sinf(gait->heading_rad) };
    const float ahead = (away.x * fwd.x + away.y * fwd.y) / AT_HOME_AHEAD_M;
    const float aside_m = now->speed_mps > CREEP_FROM_MPS ? CREEP_ASIDE_M : AT_HOME_M;
    const float aside = (away.y * fwd.x - away.x * fwd.y) / aside_m;
    return foot->planted && ahead * ahead + aside * aside < 1 &&
           fabsf(turned) < STAND_TOES_OUT_RAD + AT_HOME_RAD;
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
    const float part = foot_landing_phase(gait, side) / now->stride.duty;
    float pitch = 0;
    if (part < FLAT_FROM) {
        pitch = strike_pitch(gait) * (1 - part / FLAT_FROM);
    } else if (part > HEEL_RISES_FROM) {
        float rise = fminf((part - HEEL_RISES_FROM) / (1 - HEEL_RISES_FROM), 1);
        pitch = -lerpf(TOE_OFF_WALK_RAD * glides(gait), TOE_OFF_RUN_RAD, gait->run) * gait->vigour *
                rise * rise;
    }
    const float most = PITCH_MAX_RADPS * now->dt_s;
    const Foot before = *foot;
    foot->pitch_rad += clampf(pitch - foot->pitch_rad, -most, most);
    foot->ankle = ankle_over(gait->build, foot->sole, foot->heading_rad, foot->pitch_rad);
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
    const Vec3 hip = hero_pose_hip(gait, side);
    if (reaches(gait->build, hip, foot->ankle)) {
        return true;
    }
    float flat = fminf(foot->pitch_rad, 0), steep = TOES_LAST_RAD;
    if (!reaches(gait->build, hip, ankle_over(gait->build, foot->sole, foot->heading_rad, steep))) {
        return false;
    }
    for (int32_t i = 0; i < TOES_ROUNDS; i++) {
        const float middle = (flat + steep) / 2;
        const bool enough = reaches(gait->build, hip,
                                    ankle_over(gait->build, foot->sole, foot->heading_rad, middle));
        *(enough ? &steep : &flat) = middle;
    }
    foot->pitch_rad = steep;
    foot->ankle = ankle_over(gait->build, foot->sole, foot->heading_rad, foot->pitch_rad);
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
static void plant(const BodyBuild *build, Foot *foot, Vec3 sole) {
    foot->planted = true;
    foot->may_lift = false;
    foot->sole = sole;
    foot->ankle = ankle_over(build, sole, foot->heading_rad, foot->pitch_rad);
    foot->path_vel = (Vec3){ 0 };
}

/* The landing place is worked out anew in every step, from how she moves now, and the smoothest
 * way there from where the ankle is and how it moves: she can stop or turn in mid step. */
static void swing_to_landing(HeroGait *gait, const GaitStep *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    const float left_s = foot_landing_in_s(gait, now, side);
    const float toes_out =
        lerpf(lerpf(STAND_TOES_OUT_RAD, WALK_TOES_OUT_RAD, gait->vigour), 0, gait->run);
    const float heading = foot_landing_heading(gait, now, left_s) + side_sign(side) * toes_out;
    const float share = fminf(now->dt_s / fmaxf(left_s, 1e-6f), 1);
    const float most = FOOT_TURN_MAX_RADPS * now->dt_s;
    foot->heading_rad +=
        clampf(remainderf(heading - foot->heading_rad, TAU_F) * share, -most, most);
    if (left_s <= now->dt_s) {
        land(gait, now, side, (Strike){ strike_pitch(gait), left_s });
        return;
    }
    foot->swing += (1 - foot->swing) * share;
    const Vec3 sole = foot_landing_place(gait, now, side), vel = now->motion->vel;
    Vec3 landing = ankle_over(gait->build, sole, heading, strike_pitch(gait));
    Vec3 arrival = { vel.x * ARRIVAL_SHARE, vel.y * ARRIVAL_SHARE, 0 };
    glide(foot, (Arrival){ .at = landing, .vel = arrival, .in_s = left_s }, now->dt_s);
    foot->pitch_rad = lerpf(foot->lift_pitch_rad, strike_pitch(gait),
                            smooth(foot->swing / lerpf(0.7f, 0.95f, gait->run)));
    const float lift_m =
        lerpf(lerpf(STEP_LIFT_M, WALK_LIFT_M, gait->vigour) * (gait->stance.slides ? SLIDES : 1),
              run_lift_m(gait, now->speed_mps), gait->run);
    const float was_m = foot->ankle.z;
    foot->ankle = foot->path;
    foot->ankle.z += lift_m * lift_shape(foot->swing) + over_snow(gait, foot->swing);
    stay_above_ground(gait->build, now, foot, was_m);
    pull_into_reach(gait, side);
}

/* was_m: how high the ankle was a step ago. The side of a step does not throw it up at once. */
static void stay_above_ground(const BodyBuild *build, const GaitStep *now, Foot *foot, float was_m) {
    const Vec2 at = { foot->ankle.x, foot->ankle.y };
    const float over_m = ankle_over(build, (Vec3){ 0, 0, 0 }, 0, foot->pitch_rad).z;
    const float top_m = foot_landing_ground_near(now, at, FOOT_RIM_M).z + over_m;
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
    if (now->around->colliders && !foot->planted) {
        *foot = before;
        feel_for_ground(gait, now, side);
    }
}

/* Off a step the ground is lower than her leg reaches: the foot goes on with her, on its way down
 * there, until it does. */
static void feel_for_ground(HeroGait *gait, const GaitStep *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    const Vec3 vel = { now->motion->vel.x, now->motion->vel.y, 0 };
    const Vec3 sole = foot_landing_place(gait, now, side);
    const Vec3 at = ankle_over(gait->build, sole, foot->heading_rad, foot->pitch_rad);
    const float was_m = foot->ankle.z;
    glide(foot, (Arrival){ .at = at, .vel = vel, .in_s = FOOT_SWING_MIN_S }, now->dt_s);
    foot->ankle = foot->path;
    stay_above_ground(gait->build, now, foot, was_m);
    pull_into_reach(gait, side);
}

/* As near to `at` as the leg reaches from where the hips are. Where there is no ground within reach
 * the foot waits over it for the hips, which are on their way down for it. */
static void set_down(HeroGait *gait, const GaitStep *now, int32_t side, Vec2 at) {
    Foot *foot = &gait->foot[side];
    const Vec3 hip = hero_pose_hip(gait, side);
    const Vec3 over = ankle_over(gait->build, (Vec3){ 0, 0, 0 }, foot->heading_rad, foot->pitch_rad);
    Vec3 sole = foot_landing_ground(now, (Vec2){ at.x - over.x, at.y - over.y });
    for (int32_t i = 0; i < SET_DOWN_ROUNDS && !reaches(gait->build, hip, vec3_add(sole, over)); i++) {
        const float reach_m = SURE_REACH * leg_level_reach(gait->build, hip.z - sole.z - over.z);
        at = foot_landing_within((Vec2){ hip.x, hip.y }, at, reach_m);
        sole = foot_landing_ground(now, (Vec2){ at.x - over.x, at.y - over.y });
    }
    if (reaches(gait->build, hip, vec3_add(sole, over))) {
        plant(gait->build, foot, sole);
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
    const float aside_m = side_sign(side) * FOOT_ASIDE_M;
    Vec3 place = { pos.x + fwd.x * ahead_m - fwd.y * aside_m,
                   pos.y + fwd.y * ahead_m + fwd.x * aside_m,
                   pos.z + gait->build->ankle_m + fminf(room_m, HANG_TUCK_M) };
    place = vec3_add(place, vec3_scale(vel, HANG_EASE_S));
    glide(foot, (Arrival){ .at = place, .vel = vel, .in_s = HANG_EASE_S }, now->dt_s);
    foot->pitch_rad =
        lerpf(foot->pitch_rad, -fminf(room_m, 0.5f), 1 - expf(-now->dt_s / HANG_EASE_S));
    const float was_m = foot->ankle.z;
    foot->ankle = foot->path;
    stay_above_ground(gait->build, now, foot, was_m);
    pull_into_reach(gait, side);
}

/* a runner of her pace lands on the middle of the foot, a walker on the heel */
static float strike_pitch(const HeroGait *gait) {
    return HEEL_STRIKE_RAD * gait->vigour * (1 - gait->run) * glides(gait);
}

/* In a hakama her soles stay nearer to level: she sets the feet down softly and lets them glide. */
static float glides(const HeroGait *gait) {
    const float soles = gait->walk ? gait->walk->manner.soles : 1;
    return lerpf(1, gait->stance.slides ? SLIDES : soles, hero_gait_recorded(gait));
}

/* the leg folds as it swings through: a runner's heel comes up behind the knee */
static float run_lift_m(const HeroGait *gait, float speed_mps) {
    if (gait->walk && gait->walk->manner.kicks > 0) {
        return gait->walk->manner.kicks * gait->build->kicks * gait->build->hip_m *
               fminf(speed_mps / KICKS_FULL_MPS, 1);
    }
    return fminf(RUN_LIFT_S * speed_mps, RUN_LIFT_MAX_M);
}

/* Toes up, the foot turns on its heel; heel up, on its ball. */
static Vec3 ankle_over(const BodyBuild *build, Vec3 sole, float heading_rad, float pitch_rad) {
    const float pivot_m = pitch_rad > 0 ? -build->heel_back_m : build->ball_ahead_m;
    const float c = cosf(pitch_rad), s = sinf(pitch_rad);
    const float ahead_m = pivot_m - pivot_m * c - build->ankle_m * s;
    return (Vec3){ sole.x + cosf(heading_rad) * ahead_m, sole.y + sinf(heading_rad) * ahead_m,
                   sole.z - pivot_m * s + build->ankle_m * c };
}

bool hero_foot_is_behind(const HeroGait *gait, int32_t side) {
    const Foot *foot = &gait->foot[side];
    const Vec3 leg = vec3_sub(foot->sole, hero_pose_hip(gait, side));
    return leg.x * cosf(foot->heading_rad) + leg.y * sinf(foot->heading_rad) < 0;
}

float hero_foot_sink_wanted(const HeroGait *gait, const GaitStep *now, int32_t side) {
    const Foot *foot = &gait->foot[side];
    Vec3 hip = hero_pose_hip(gait, side), ankle;
    if (!now->motion->grounded) {
        return 0;
    }
    if (foot->planted) {
        ankle = ankle_over(gait->build, foot->sole, foot->heading_rad,
                           hero_foot_is_behind(gait, side) ? TOES_LAST_RAD : 0);
    } else {
        const float left_s = foot_landing_in_s(gait, now, side);
        if (left_s > SINK_AHEAD_S) {
            return 0;
        }
        ankle = ankle_over(gait->build, foot_landing_place(gait, now, side), gait->heading_rad, 0);
        hip = foot_landing_hip(gait, now, side, left_s);
    }
    const float needed_m = drop_to_reach(gait->build, hip, ankle);
    return needed_m > SINK_MAX_M ? 0 : fmaxf(needed_m, 0);
}

/* how much lower the hip has to be; infinite when the ankle is further away than the leg is long */
static float drop_to_reach(const BodyBuild *build, Vec3 hip, Vec3 ankle) {
    const Vec3 leg = vec3_sub(hip, ankle);
    const float room_sq = leg_reach_m(build) * leg_reach_m(build) - leg.x * leg.x - leg.y * leg.y;
    return room_sq < 0 ? INFINITY : leg.z - sqrtf(room_sq);
}

static bool reaches(const BodyBuild *build, Vec3 hip, Vec3 ankle) {
    const Vec3 leg = vec3_sub(ankle, hip);
    const float slack = 1 + 1e-5f; /* set down at the very end of the reach is within it */
    return vec3_dot(leg, leg) <= leg_reach_m(build) * leg_reach_m(build) * slack;
}

static void pull_into_reach(HeroGait *gait, int32_t side) {
    Foot *foot = &gait->foot[side];
    const Vec3 hip = hero_pose_hip(gait, side);
    const Vec3 leg = vec3_sub(foot->ankle, hip);
    const float reach_m = vec3_len(leg);
    const float swing_reach_m = SWING_REACH * (gait->build->thigh_m + gait->build->shank_m);
    if (!foot->planted && reach_m > swing_reach_m) {
        const Vec3 back = vec3_scale(leg, swing_reach_m / reach_m - 1);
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

/* what the ankle rises more than on bare ground; t: 0..1 of the swing */
static float over_snow(const HeroGait *gait, float t) {
    const float most_m = fminf(SNOW_LIFTS * gait->snow_m, SNOW_LIFT_MAX_M);
    return most_m * smooth(t / OUT_OF_SNOW_BY) * smooth((1 - t) / (1 - INTO_SNOW_FROM));
}

/* 0 to 1 with level ends */
static float smooth(float t) {
    t = clampf(t, 0, 1);
    return t * t * (3 - 2 * t);
}
