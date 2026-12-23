#include "hero_gait.h"

#include <assert.h>
#include <math.h>
#include <string.h>

#include "fnv.h"
#include "hero_pose.h"
#include "physics_constants.h"

/* walking turns to running at this Froude number v^2 / (g l), give or take, so she does not
 * dither between them */
#define GAIT_CHANGE_FROUDE 0.5f
#define GAIT_CHANGE_SLACK_MPS 0.1f /* each way: 0.2 m/s between starting and ceasing to run */
/* stride = 2.3 l Froude^0.3 for walking and running animals (Alexander 1976) */
#define STRIDE_OF_LEG 2.3f
#define STRIDE_FROUDE_POWER 0.3f
#define MAX_STRIDE_HZ (3.1f / 2) /* faster than that she lengthens her steps instead */
#define MIN_STRIDE_HZ 0.8f       /* slower than a stroll she shortens them instead */
#define WALK_DUTY 0.62f
#define RUN_DUTY 0.35f
/* The ground a running foot can stay on while the hips pass over it. It hardly grows with speed:
 * 0.70 to 0.82 m from 2.5 to 3.6 m/s (Frontiers in Physiology 2022, 1044363, contact times by
 * speed); past that a faster runner is in the air for longer. */
#define RUN_CONTACT_MAX_M (0.92f * HIP_HEIGHT_M)
/* how much of its stance the foot is ahead of the hips; walking less than half because the leg is
 * longer at its end, with the heel up */
#define WALK_STANCE_AHEAD 0.37f
#define RUN_STANCE_AHEAD 0.28f

#define FULL_WALK_MPS 1.35f /* from here on arms and hips swing fully */
#define VIGOUR_EASE_S 0.12f
#define RUN_EASE_S 0.15f
#define SPEED_EASE_S 0.10f
#define PUSH_EASE_S 0.08f
#define PUSH_MAX_MPS2 7.0f /* what shoes on dry ground hold, a friction of 0.7 */
#define TURN_EASE_S 0.10f
#define TURN_MAX_RADPS 7.0f
#define LOOK_MAX_RAD (PI_F / 4)
#define LOOK_EASE_S 0.08f
#define LOOK_MAX_RADPS 6.0f /* on top of the body's */

/* where the feet go: from the middle line, and the toes outwards */
#define STAND_HALF_WIDTH_M 0.085f
#define WALK_HALF_WIDTH_M 0.050f
#define RUN_HALF_WIDTH_M 0.025f
#define STAND_TOES_OUT_RAD 0.21f
#define WALK_TOES_OUT_RAD 0.10f
#define REST_FOOT_AHEAD_M 0.07f /* the eased left foot, when she stands */
#define AT_HOME_M 0.05f         /* a foot this near its place need not step to it */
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
/* The hips sink for a foot they could not reach otherwise: like a weight on a spring, never at once
 */
#define SINK_MAX_M 0.14f
#define SINK_PER_S 14.0f
#define SINK_AHEAD_S 0.25f    /* so long before a foot comes down they start to */
#define HOLD_KICK 0.5f        /* so much of being held down they keep as speed: ends it softly */
#define DROP_MAX_MPS 1.2f     /* the hips never go down faster for a foot, but let it go */
#define SWING_MIN_S 0.07f     /* no foot is put down again sooner than this after it is lifted */
#define OVERDUE_SWING 0.9f    /* so far on its way a foot comes down though its time has jumped */
#define LANDING_SINK_M 0.08f  /* a step is not longer than the leg reaches with the hips so low */
#define SET_DOWN_ROUNDS 3     /* on level ground one is enough */
#define TOES_ROUNDS 6         /* halvings: to 1 degree */
#define TOES_LAST_RAD (-1.3f) /* the steepest a foot stands on its ball before it lets go */
#define LEG_REACH_M (0.9995f * (THIGH_M + SHANK_M))
#define SWING_REACH_M (0.99f * (THIGH_M + SHANK_M)) /* a leg in the air is not thrown straight */
#define HANG_EASE_S 0.15f /* feet of a jumper come under her in this time */
#define HANG_TUCK_M 0.16f
#define HANG_STAGGER_M 0.12f

typedef struct {
    const HeroMotion *motion;
    const Terrain *terrain;
    float dt_s, speed_mps;
    Stride stride;
    Stride posture; /* the stride her hips move by: of the speed she has felt so far */
} StepContext;

typedef struct { /* one axis of a moving point */
    float at, vel, acc;
} Glide;

typedef struct {
    Vec3 at, vel;
    float in_s;
} Arrival;

typedef struct { /* how a foot comes down */
    float heading_rad, pitch_rad, in_s;
} Strike;

static void track_motion(HeroGait *gait, const StepContext *now);
static float gait_change_mps(void);
static Vec2 push_felt(HeroGait *gait, const StepContext *now);
static void turn_to_face(HeroGait *gait, const StepContext *now);
static float closer(float gap, float ease_s, float most, float dt_s);
static Stride stride_at(float speed_mps, float run);
static void advance_phase(HeroGait *gait, const StepContext *now);
static bool foot_is_home(const HeroGait *gait, const StepContext *now, int32_t side);
static float foot_phase(const HeroGait *gait, int32_t side);
static void step_foot(HeroGait *gait, const StepContext *now, int32_t side);
static void roll_on_ground(HeroGait *gait, const StepContext *now, int32_t side);
static void lift(Foot *foot);
static void swing_to_landing(HeroGait *gait, const StepContext *now, int32_t side);
static void hang_in_air(HeroGait *gait, const StepContext *now, int32_t side);
static void land(HeroGait *gait, const StepContext *now, int32_t side, Strike strike);
static void touch_down(HeroGait *gait, const StepContext *now, int32_t side);
static void set_down(HeroGait *gait, const StepContext *now, int32_t side, Vec2 at);
static void plant(Foot *foot, Vec3 sole);
static Vec3 landing_place(const HeroGait *gait, const StepContext *now, int32_t side);
static float strike_pitch(const HeroGait *gait);
static Vec3 ankle_over(Vec3 sole, float heading_rad, float pitch_rad);
static Vec3 on_ground(const StepContext *now, Vec2 at);
static void sink_hips(HeroGait *gait, const StepContext *now);
static void hold_hips_down(HeroGait *gait, const StepContext *now);
static bool is_behind(const HeroGait *gait, int32_t side);
static float sink_wanted(const HeroGait *gait, const StepContext *now, int32_t side);
static Vec3 hip_in(const HeroGait *gait, const StepContext *now, int32_t side, float in_s);
static float drop_to_reach(Vec3 hip, Vec3 ankle);
static float level_reach(float height_m);
static Vec2 within(Vec2 middle, Vec2 at, float radius_m);
static bool keep_on_ground(HeroGait *gait, int32_t side);
static bool reaches(Vec3 hip, Vec3 ankle);
static void stay_above_ground(const StepContext *now, Foot *foot);
static Side leading_side(const HeroGait *gait);
static float time_to_strike(const HeroGait *gait, const StepContext *now, int32_t side);
static void pull_into_reach(HeroGait *gait, int32_t side);
static void glide(Foot *foot, Arrival to, float dt_s);
static Glide glide_axis(Glide from, float to, float to_vel, float s);
static float lift_shape(float t);
static float eased(float from, float to, float share);
static float smooth(float t);

void hero_gait_stand(HeroGait *gait, const HeroMotion *motion, const Terrain *terrain) {
    memset(gait, 0, sizeof *gait);
    gait->heading_rad = gait->facing_rad = motion->facing_rad;
    const Stride none = stride_at(0, 0);
    StepContext now = { motion, terrain, 0, 0, none, none };
    hero_pose_trunk(gait, motion->pos, none);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        gait->foot[side].heading_rad = gait->heading_rad + side_sign(side) * STAND_TOES_OUT_RAD;
        plant(&gait->foot[side], landing_place(gait, &now, side));
        gait->sink_m = fmaxf(gait->sink_m, sink_wanted(gait, &now, side));
    }
    gait->body.joint[JOINT_PELVIS].z -= gait->sink_m;
    gait->hips_m = gait->body.joint[JOINT_PELVIS].z - motion->pos.z;
    hero_pose_limbs(gait);
    skeleton_begin_step(&gait->body);
}

void hero_gait_step(HeroGait *gait, const HeroMotion *motion, const Terrain *terrain, float dt_s) {
    assert(isfinite(motion->vel.x + motion->vel.y + motion->pos.z + motion->facing_rad));
    skeleton_begin_step(&gait->body);
    StepContext now = { .motion = motion,
                        .terrain = terrain,
                        .dt_s = dt_s,
                        .speed_mps = vec2_len((Vec2){ motion->vel.x, motion->vel.y }) };
    track_motion(gait, &now);
    now.stride = stride_at(now.speed_mps, gait->run);
    /* she does not bounce slower than at the slowest run, or she would fall for longer and deeper
     */
    now.posture = stride_at(fmaxf(vec2_len(gait->vel), gait->run * gait_change_mps()), gait->run);
    advance_phase(gait, &now);
    hero_pose_trunk(gait, motion->pos, now.posture);
    sink_hips(gait, &now);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        step_foot(gait, &now, side);
    }
    gait->airborne = !motion->grounded;
    hero_pose_limbs(gait);
}

/* field by field; the joints and axes follow from the rest */
uint32_t hero_gait_hash(const HeroGait *gait) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, gait->body.joint, sizeof gait->body.joint);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Foot *foot = &gait->foot[side];
        const uint8_t flags = (uint8_t)(foot->planted | foot->may_lift << 1);
        const float state[] = { foot->heading_rad, foot->pitch_rad, foot->swing,
                                foot->lift_pitch_rad };
        const Vec3 way[] = { foot->ankle, foot->sole, foot->path, foot->path_vel, foot->path_acc };
        hash = fnv1a_bytes(hash, &flags, sizeof flags);
        hash = fnv1a_bytes(hash, state, sizeof state);
        hash = fnv1a_bytes(hash, way, sizeof way);
    }
    const float state[] = { gait->phase,   gait->heading_rad, gait->facing_rad, gait->look_rad,
                            gait->run,     gait->vigour,      gait->vel.x,      gait->vel.y,
                            gait->accel.x, gait->accel.y,     gait->sink_m,     gait->sink_mps,
                            gait->hips_m };
    const uint8_t flags = (uint8_t)(gait->running | gait->airborne << 1);
    hash = fnv1a_bytes(hash, state, sizeof state);
    return fnv1a_bytes(hash, &flags, sizeof flags);
}

static void track_motion(HeroGait *gait, const StepContext *now) {
    const float dt_s = now->dt_s;
    gait->accel = vec2_lerp(gait->accel, push_felt(gait, now), 1 - expf(-dt_s / PUSH_EASE_S));
    const float slack_mps = gait->running ? -GAIT_CHANGE_SLACK_MPS : GAIT_CHANGE_SLACK_MPS;
    gait->running = now->speed_mps > gait_change_mps() + slack_mps;
    gait->run = eased(gait->run, gait->running ? 1 : 0, dt_s / RUN_EASE_S);
    gait->vigour =
        eased(gait->vigour, fminf(now->speed_mps / FULL_WALK_MPS, 1), dt_s / VIGOUR_EASE_S);
    turn_to_face(gait, now);
}

static float gait_change_mps(void) {
    return sqrtf(GAIT_CHANGE_FROUDE * GRAVITY_MPS2 * HIP_HEIGHT_M);
}

/* Her own speed follows the body's no faster than her shoes could push her. So a body that is
 * stopped or thrown about within one step makes her lean for as long as it would take, and a
 * steady acceleration is felt as it is. */
static Vec2 push_felt(HeroGait *gait, const StepContext *now) {
    Vec2 vel = { now->motion->vel.x, now->motion->vel.y };
    Vec2 push = vec2_scale(vec2_sub(vel, gait->vel), 1 / SPEED_EASE_S);
    float strength = vec2_len(push);
    if (strength > PUSH_MAX_MPS2) {
        push = vec2_scale(push, PUSH_MAX_MPS2 / strength);
    }
    gait->vel = vec2_add(gait->vel, vec2_scale(push, now->dt_s));
    return push;
}

/* the body turns to where she means to go, and the head is there first, as far as a neck turns */
static void turn_to_face(HeroGait *gait, const StepContext *now) {
    gait->facing_rad = now->motion->facing_rad;
    const float turn = remainderf(gait->facing_rad - gait->heading_rad, TAU_F);
    const float turned = closer(turn, TURN_EASE_S, TURN_MAX_RADPS, now->dt_s);
    gait->heading_rad = remainderf(gait->heading_rad + turned, TAU_F);
    const float look = clampf(turn - turned, -LOOK_MAX_RAD, LOOK_MAX_RAD);
    gait->look_rad += closer(look - gait->look_rad, LOOK_EASE_S, LOOK_MAX_RADPS, now->dt_s);
}

/* what a step closes of a gap that eases out, but no faster than `most` a second */
static float closer(float gap, float ease_s, float most, float dt_s) {
    return clampf(gap * (1 - expf(-dt_s / ease_s)), -most * dt_s, most * dt_s);
}

static Stride stride_at(float speed_mps, float run) {
    const float froude = speed_mps * speed_mps / (GRAVITY_MPS2 * HIP_HEIGHT_M);
    const float natural_m = STRIDE_OF_LEG * HIP_HEIGHT_M * powf(froude, STRIDE_FROUDE_POWER);
    Stride stride;
    stride.rate_hz = clampf(speed_mps / fmaxf(natural_m, 1e-3f), MIN_STRIDE_HZ, MAX_STRIDE_HZ);
    stride.length_m = speed_mps / stride.rate_hz;
    const float run_duty = fminf(RUN_DUTY, RUN_CONTACT_MAX_M / fmaxf(stride.length_m, 1e-3f));
    stride.duty = lerpf(WALK_DUTY, run_duty, run);
    return stride;
}

/* In the air the stride waits as the next foot is about to strike: that one is ahead and will take
 * her weight, whenever she comes down.
 * Standing with both feet in place, the stride waits just before a foot leaves the ground, so that
 * the first step starts at once: with the foot further back on her way. */
static void advance_phase(HeroGait *gait, const StepContext *now) {
    const bool still = now->speed_mps < HERO_STILL_MPS;
    if (!now->motion->grounded) {
        const float strike = leading_side(gait) == SIDE_LEFT ? 0 : 0.5f;
        const float to_strike = remainderf(strike - gait->phase, 1);
        gait->phase += to_strike * (1 - expf(-now->dt_s / HANG_EASE_S));
        gait->phase -= floorf(gait->phase);
        return;
    }
    if (still && foot_is_home(gait, now, SIDE_LEFT) && foot_is_home(gait, now, SIDE_RIGHT)) {
        Vec3 apart = vec3_sub(gait->foot[SIDE_LEFT].sole, gait->foot[SIDE_RIGHT].sole);
        Vec2 way = { cosf(gait->facing_rad), sinf(gait->facing_rad) };
        bool left_first = apart.x * way.x + apart.y * way.y <= 0;
        gait->phase = now->stride.duty - (left_first ? 0 : 0.5f);
        gait->foot[SIDE_LEFT].may_lift = gait->foot[SIDE_RIGHT].may_lift = false;
        gait->foot[left_first ? SIDE_LEFT : SIDE_RIGHT].may_lift = true;
        return;
    }
    gait->phase += now->stride.rate_hz * now->dt_s;
    gait->phase -= floorf(gait->phase);
}

static bool foot_is_home(const HeroGait *gait, const StepContext *now, int32_t side) {
    const Foot *foot = &gait->foot[side];
    Vec3 away = vec3_sub(landing_place(gait, now, side), foot->sole);
    float turned = remainderf(foot->heading_rad - gait->heading_rad, TAU_F);
    return foot->planted && away.x * away.x + away.y * away.y < AT_HOME_M * AT_HOME_M &&
           fabsf(turned) < STAND_TOES_OUT_RAD + AT_HOME_RAD;
}

/* 0 as its heel strikes */
static float foot_phase(const HeroGait *gait, int32_t side) {
    float phase = gait->phase + (side == SIDE_LEFT ? 0 : 0.5f);
    return phase - floorf(phase);
}

/* A foot that had to leave the ground early does not wait in the air for its turn: it takes no
 * longer than any other step and is down before. One that left late takes its time and is down
 * after. */
static float time_to_strike(const HeroGait *gait, const StepContext *now, int32_t side) {
    const float whole_swing = (1 - now->stride.duty) * (1 - gait->foot[side].swing);
    const float left_s = fminf(1 - foot_phase(gait, side), whole_swing) / now->stride.rate_hz;
    return fmaxf(left_s, (1 - gait->foot[side].swing) * SWING_MIN_S);
}

/* the one that strikes next or has just done so */
static Side leading_side(const HeroGait *gait) {
    return fabsf(remainderf(gait->phase, 1)) < 0.25f ? SIDE_LEFT : SIDE_RIGHT;
}

static void step_foot(HeroGait *gait, const StepContext *now, int32_t side) {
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
    const bool may_stay = now->speed_mps < HERO_STILL_MPS && foot_is_home(gait, now, side);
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

/* Out of a jump on the spot both feet come down. On the move only the one that is ahead does, and
 * the other swings on through: with both down she would be dragged along by her body. */
static void touch_down(HeroGait *gait, const StepContext *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    lift(foot);
    if (now->speed_mps < HERO_STILL_MPS || side == (int32_t)leading_side(gait)) {
        set_down(gait, now, side, (Vec2){ foot->ankle.x, foot->ankle.y });
    }
}

/* The heel comes down, the sole lies flat, the heel comes up over the ball: the point the foot
 * turns on is still, so nothing slides. */
static void roll_on_ground(HeroGait *gait, const StepContext *now, int32_t side) {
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
    foot->pitch_rad += clampf(pitch - foot->pitch_rad, -most, most);
    const Vec3 before = foot->ankle;
    foot->ankle = ankle_over(foot->sole, foot->heading_rad, foot->pitch_rad);
    const bool stays = keep_on_ground(gait, side);
    foot->path_vel = vec3_scale(vec3_sub(foot->ankle, before), 1 / now->dt_s);
    if (!stays) {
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

static void plant(Foot *foot, Vec3 sole) {
    foot->planted = true;
    foot->sole = sole;
    foot->ankle = ankle_over(sole, foot->heading_rad, foot->pitch_rad);
    foot->path_vel = (Vec3){ 0 };
}

/* The landing place is worked out anew in every step, from how she moves now, and the smoothest
 * way there from where the ankle is and how it moves: she can stop or turn in mid step. */
static void swing_to_landing(HeroGait *gait, const StepContext *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    const float left_s = time_to_strike(gait, now, side);
    const float toes_out =
        lerpf(lerpf(STAND_TOES_OUT_RAD, WALK_TOES_OUT_RAD, gait->vigour), 0, gait->run);
    const float heading = gait->heading_rad + side_sign(side) * toes_out;
    const bool overdue = foot->swing > OVERDUE_SWING && foot_phase(gait, side) < now->stride.duty;
    if (overdue || left_s <= now->dt_s) {
        land(gait, now, side, (Strike){ heading, strike_pitch(gait), overdue ? 0 : left_s });
        return;
    }
    const float share = now->dt_s / left_s;
    foot->swing += (1 - foot->swing) * share;
    foot->heading_rad += remainderf(heading - foot->heading_rad, TAU_F) * share;
    const Vec3 sole = landing_place(gait, now, side), vel = now->motion->vel;
    Vec3 landing = ankle_over(sole, heading, strike_pitch(gait));
    Vec3 arrival = { vel.x * ARRIVAL_SHARE, vel.y * ARRIVAL_SHARE, 0 };
    glide(foot, (Arrival){ .at = landing, .vel = arrival, .in_s = left_s }, now->dt_s);
    foot->pitch_rad = lerpf(foot->lift_pitch_rad, strike_pitch(gait),
                            smooth(foot->swing / lerpf(0.7f, 0.95f, gait->run)));
    const float lift_m = lerpf(lerpf(STEP_LIFT_M, WALK_LIFT_M, gait->vigour),
                               fminf(RUN_LIFT_S * now->speed_mps, RUN_LIFT_MAX_M), gait->run);
    foot->ankle = foot->path;
    foot->ankle.z += lift_m * lift_shape(foot->swing);
    stay_above_ground(now, foot);
    pull_into_reach(gait, side);
}

static void stay_above_ground(const StepContext *now, Foot *foot) {
    const Vec3 ground = on_ground(now, (Vec2){ foot->ankle.x, foot->ankle.y });
    foot->ankle.z = fmaxf(foot->ankle.z, ankle_over(ground, 0, foot->pitch_rad).z);
}

/* Down where its way has led it: the place it was meant for may have changed with her speed in this
 * very step, and a foot does not leap. */
static void land(HeroGait *gait, const StepContext *now, int32_t side, Strike strike) {
    Foot *foot = &gait->foot[side];
    foot->heading_rad = strike.heading_rad;
    foot->pitch_rad = strike.pitch_rad;
    const Vec3 ankle = vec3_add(foot->path, vec3_scale(foot->path_vel, strike.in_s));
    set_down(gait, now, side, (Vec2){ ankle.x, ankle.y });
}

/* As near to `at` as the leg reaches from where the hips are. Where there is no ground within reach
 * the foot goes on to its next step. */
static void set_down(HeroGait *gait, const StepContext *now, int32_t side, Vec2 at) {
    Foot *foot = &gait->foot[side];
    const Vec3 hip = hero_pose_hip(&gait->body, side);
    const Vec3 over = ankle_over((Vec3){ 0, 0, 0 }, foot->heading_rad, foot->pitch_rad);
    Vec3 sole = on_ground(now, (Vec2){ at.x - over.x, at.y - over.y });
    for (int32_t i = 0; i < SET_DOWN_ROUNDS && !reaches(hip, vec3_add(sole, over)); i++) {
        at = within((Vec2){ hip.x, hip.y }, at, level_reach(hip.z - sole.z - over.z));
        sole = on_ground(now, (Vec2){ at.x - over.x, at.y - over.y });
    }
    if (reaches(hip, vec3_add(sole, over))) {
        plant(foot, sole);
    } else {
        lift(foot);
        pull_into_reach(gait, side);
    }
}

/* in a jump or a fall: under her, one a little ahead, tucked up as far as there is room */
static void hang_in_air(HeroGait *gait, const StepContext *now, int32_t side) {
    Foot *foot = &gait->foot[side];
    const Vec3 pos = now->motion->pos, vel = now->motion->vel;
    const float room_m = fmaxf(pos.z - terrain_height(now->terrain, pos.x, pos.y), 0);
    const Vec2 fwd = { cosf(gait->heading_rad), sinf(gait->heading_rad) };
    const float ahead_m = side == (int32_t)leading_side(gait) ? HANG_STAGGER_M : -HANG_STAGGER_M;
    const float aside_m = side_sign(side) * STAND_HALF_WIDTH_M;
    Vec3 place = { pos.x + fwd.x * ahead_m - fwd.y * aside_m,
                   pos.y + fwd.y * ahead_m + fwd.x * aside_m,
                   pos.z + ANKLE_HEIGHT_M + fminf(room_m, HANG_TUCK_M) };
    place = vec3_add(place, vec3_scale(vel, HANG_EASE_S));
    glide(foot, (Arrival){ .at = place, .vel = vel, .in_s = HANG_EASE_S }, now->dt_s);
    foot->pitch_rad = eased(foot->pitch_rad, -fminf(room_m, 0.5f), now->dt_s / HANG_EASE_S);
    foot->ankle = foot->path;
    stay_above_ground(now, foot);
    pull_into_reach(gait, side);
}

/* The point under the ankle where the foot comes down: from where the body will be then, ahead by
 * the first part of its stance; and against the way she pushes, because to speed up she must lean
 * ahead of her feet: h a / g is where the ground's push goes through her centre of mass. */
static Vec3 landing_place(const HeroGait *gait, const StepContext *now, int32_t side) {
    const HeroMotion *m = now->motion;
    const float swing_s = time_to_strike(gait, now, side);
    const float ahead_s = lerpf(WALK_STANCE_AHEAD, RUN_STANCE_AHEAD, gait->run) * now->stride.duty /
                          now->stride.rate_hz;
    Vec2 at = { m->pos.x + m->vel.x * (swing_s + ahead_s),
                m->pos.y + m->vel.y * (swing_s + ahead_s) };
    Vec2 push = vec2_scale(gait->accel, HIP_HEIGHT_M / GRAVITY_MPS2);
    const float push_m = vec2_len(push);
    at = vec2_sub(at, push_m > PUSH_MAX_M ? vec2_scale(push, PUSH_MAX_M / push_m) : push);
    const float rest = 1 - gait->vigour;
    const float aside_m =
        side_sign(side) * lerpf(lerpf(STAND_HALF_WIDTH_M, WALK_HALF_WIDTH_M, gait->vigour),
                                RUN_HALF_WIDTH_M, gait->run);
    const float ahead_m = side == SIDE_LEFT ? REST_FOOT_AHEAD_M * rest : 0;
    const Vec2 fwd = { cosf(gait->heading_rad), sinf(gait->heading_rad) };
    at.x += fwd.x * ahead_m - fwd.y * aside_m;
    at.y += fwd.y * ahead_m + fwd.x * aside_m;
    /* no further from the hip, as it will be then, than the leg reaches with the hips sunk a bit */
    const Vec3 hip = hip_in(gait, now, side, swing_s), ground = on_ground(now, at);
    const float height_m = hip.z - ground.z - ANKLE_HEIGHT_M - LANDING_SINK_M;
    return on_ground(now, within((Vec2){ hip.x, hip.y }, at, level_reach(height_m)));
}

/* She may stand on something the terrain does not know, so the ground elsewhere is hers and the
 * difference the terrain makes. */
static Vec3 on_ground(const StepContext *now, Vec2 at) {
    const Vec3 pos = now->motion->pos;
    float rise_m =
        terrain_height(now->terrain, at.x, at.y) - terrain_height(now->terrain, pos.x, pos.y);
    return (Vec3){ at.x, at.y, pos.z + rise_m };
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

/* The hips are as high as the gait asks, less what the feet need: a critically damped spring goes
 * after that, solved exactly, so they never jump whatever her feet do. */
static void sink_hips(HeroGait *gait, const StepContext *now) {
    float wanted_m = 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        wanted_m = fmaxf(wanted_m, sink_wanted(gait, now, side));
    }
    const float left_m = gait->sink_m - wanted_m;
    const float kick_m = (gait->sink_mps + SINK_PER_S * left_m) * now->dt_s;
    const float decay = expf(-SINK_PER_S * now->dt_s);
    gait->sink_m = wanted_m + (left_m + kick_m) * decay;
    gait->sink_mps = (gait->sink_mps - SINK_PER_S * kick_m) * decay;
    hold_hips_down(gait, now);
    gait->body.joint[JOINT_PELVIS].z -= gait->sink_m;
    gait->hips_m = gait->body.joint[JOINT_PELVIS].z - now->motion->pos.z;
}

/* While the spring is on its way the hips do not rise beyond the leg that carries her, and go down
 * with it, but only so fast. */
static void hold_hips_down(HeroGait *gait, const StepContext *now) {
    const float asked_m = gait->body.joint[JOINT_PELVIS].z - now->motion->pos.z;
    const float most_m = asked_m - (gait->hips_m - DROP_MAX_MPS * now->dt_s);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Foot *foot = &gait->foot[side];
        const bool carries = !gait->foot[1 - side].planted && gait->run < 0.5f;
        if (!foot->planted || !now->motion->grounded || (is_behind(gait, side) && !carries)) {
            continue;
        }
        const float needed_m = fminf(sink_wanted(gait, now, side), most_m);
        if (needed_m > gait->sink_m) {
            gait->sink_mps =
                fmaxf(gait->sink_mps, HOLD_KICK * (needed_m - gait->sink_m) / now->dt_s);
            gait->sink_m = needed_m;
        }
    }
}

static bool is_behind(const HeroGait *gait, int32_t side) {
    const Foot *foot = &gait->foot[side];
    const Vec3 leg = vec3_sub(foot->sole, hero_pose_hip(&gait->body, side));
    return leg.x * cosf(foot->heading_rad) + leg.y * sinf(foot->heading_rad) < 0;
}

/* What it takes for the leg to reach its foot: a planted one, up on its ball if it is left behind,
 * or the place where one is about to come down, flat: that is what comes after the heel. */
static float sink_wanted(const HeroGait *gait, const StepContext *now, int32_t side) {
    const Foot *foot = &gait->foot[side];
    Vec3 hip = hero_pose_hip(&gait->body, side), ankle;
    if (!now->motion->grounded) {
        return 0;
    }
    if (foot->planted) {
        ankle =
            ankle_over(foot->sole, foot->heading_rad, is_behind(gait, side) ? TOES_LAST_RAD : 0);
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
static Vec3 hip_in(const HeroGait *gait, const StepContext *now, int32_t side, float in_s) {
    const Vec3 hip = hero_pose_hip(&gait->body, side), vel = now->motion->vel;
    const float then = gait->phase + now->stride.rate_hz * in_s;
    const float rise_m = hero_pose_hip_height(gait, now->posture, then) -
                         hero_pose_hip_height(gait, now->posture, gait->phase);
    return (Vec3){ hip.x + vel.x * in_s, hip.y + vel.y * in_s, hip.z + rise_m };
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
 * worked out anew each step. Hands and feet move like that by nature (Flash and Hogan 1985). */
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

/* the polynomial of the fifth degree that meets position, speed and acceleration (0 at the end) at
 * times 0 and 1, at time s */
static Glide glide_axis(Glide from, float to, float to_vel, float s) {
    const float way = to - from.at - from.vel - 0.5f * from.acc;
    const float gain = to_vel - from.vel - from.acc;
    const float c3 = 10 * way - 4 * gain - 0.5f * from.acc;
    const float c4 = -15 * way + 7 * gain + from.acc;
    const float c5 = 6 * way - 3 * gain - 0.5f * from.acc;
    return (Glide){
        from.at + s * (from.vel + s * (0.5f * from.acc + s * (c3 + s * (c4 + s * c5)))),
        from.vel + s * (from.acc + s * (3 * c3 + s * (4 * c4 + s * 5 * c5))),
        from.acc + s * (6 * c3 + s * (12 * c4 + s * 20 * c5)),
    };
}

/* 0 at both ends, 1 at two fifths of the way: a foot rises faster than it comes down */
static float lift_shape(float t) {
    const float rest = 1 - t;
    return t * t * rest * rest * rest * (3125 / 108.0f);
}

static float eased(float from, float to, float share) {
    return to + (from - to) * expf(-share);
}

/* 0 to 1 with level ends */
static float smooth(float t) {
    t = clampf(t, 0, 1);
    return t * t * (3 - 2 * t);
}
