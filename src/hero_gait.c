#include "hero_gait.h"

#include <assert.h>
#include <math.h>
#include <string.h>

#include "fnv.h"
#include "hero_feet.h"
#include "hero_pose.h"
#include "physics_constants.h"

/* walking turns to running at this Froude number v^2 / (g l), give or take, so she does not
 * dither between them */
#define GAIT_CHANGE_FROUDE 0.5f
#define GAIT_CHANGE_SLACK_MPS 0.1f /* each way: 0.2 m/s between starting and ceasing to run */
/* stride = 2.3 l Froude^0.3 for walking and running animals (Alexander 1976) */
#define STRIDE_OF_LEG 2.3f
#define STRIDE_FROUDE_POWER 0.3f
#define HAKAMA_STEPS 0.86f       /* TASTE: so much shorter in long skirts: 0.55 m at a walk */
#define GUARD_STEPS 0.68f        /* TASTE: 0.43 m: no longer than her feet are apart on guard */
#define MAX_STRIDE_HZ (3.1f / 2) /* faster than that she lengthens her steps instead */
#define MIN_STRIDE_HZ 0.8f       /* slower than a stroll she shortens them instead */
#define TURN_STEP_RAD 0.9f       /* she turns so far on one foot at most, by quicker steps ... */
#define PIVOT_RAD 2.0f           /* with `walk`: so far, over the planted foot, */
#define TURN_MAX_STRIDE_HZ 2.2f  /* ... than these there are none */
#define LUNGE_SWING_S 0.20f
#define LUNGE_VIGOUR 0.3f
#define LUNGE_WAITS_HZ 0.01f
#define SWAY_PER_S (TAU_F * 0.9f) /* TASTE, these: a trunk that swings once in 1.1 s */
#define SWAY_DAMPS 0.4f
#define SWAY_PER_MPS2 0.022f
#define LEADS 0.5f
#define LEADS_MAX 0.6f
#define LEADS_EASE_S 0.09f
#define SETTLES_EASE_S 0.6f
#define SETS_OUT_EASE_S 0.15f
#define WALK_DUTY 0.62f
#define RUN_DUTY 0.35f
/* The ground a running foot can stay on while the hips pass over it. It hardly grows with speed:
 * 0.70 to 0.82 m from 2.5 to 3.6 m/s (Frontiers in Physiology 2022, 1044363, contact times by
 * speed); past that a faster runner is in the air for longer. */
#define RUN_CONTACT_OF_LEG 0.92f
#define HANG_EASE_S 0.15f   /* in the air her legs come to where they wait for the ground */
#define REST_EASE_S 0.15f   /* and as she comes to rest, at full vigour */
#define FULL_WALK_MPS 1.35f /* from here on arms and hips swing fully */
#define VIGOUR_EASE_S 0.12f
#define RUN_EASE_S 0.15f
#define SPEED_EASE_S 0.10f
#define PUSH_EASE_S 0.08f
#define PUSH_MAX_MPS2 7.0f  /* what shoes on dry ground hold, a friction of 0.7 */
#define CREEP_MPS 0.35f     /* slower than this no stride of hers carries her on */
#define CREEP_AHEAD_S 0.25f /* and will be slower than that so much later */
#define CLIMB_EASE_S 0.25f
#define CLIMB_FULL_MPS 0.15f /* from here on she bends to a slope as far as it asks */
#define CLIMB_FELT_M 0.5f    /* the slope before her is the rise over this way */
#define LOOK_MAX_RAD (PI_F / 4)
#define LOOK_BACK_RAD 1.2f /* with `walk`: over her shoulder as she turns about */
#define LOOK_EASE_S 0.08f
#define LOOK_MAX_RADPS 6.0f /* on top of the body's */

/* A head that is turned to look at something, unhurried: by eye. A neck turns 70 to 80 degrees and
 * bends back 60 or so; nobody walks with it at its stop. */
#define GAZE_MAX_RAD 1.0f
#define GAZE_MAX_UP_RAD 0.6f
#define GAZE_EASE_S 0.22f
#define GAZE_MAX_RADPS 2.2f

/* The hips sink for a foot they could not reach otherwise: like a weight on a spring, never at
 * once.
 */
#define SINK_PER_S 14.0f
#define HOLD_KICK 0.5f    /* so much of being held down they keep as speed: ends it softly */
#define DROP_MAX_MPS 1.2f /* the hips never go down faster for a foot, but let it go */

static void track_motion(HeroGait *gait, const GaitStep *now);
static float gait_change_mps(const BodyBuild *build);
static Vec2 push_felt(HeroGait *gait, const GaitStep *now);
static bool creeps(const HeroMotion *motion);
static float climb_before(const HeroGait *gait, const GaitStep *now);
static void live_on(HeroGait *gait, const GaitStep *now);
static void turn_to_face(HeroGait *gait, const GaitStep *now);
static float closer(float gap, float ease_s, float most, float dt_s);
static Stride stride_at(const HeroGait *gait, float speed_mps);
static Stride quick_enough_to_turn(const HeroGait *gait, Stride stride, float turn_radps);
static float lunge_rate(HeroGait *gait, Stride stride);
static void advance_phase(HeroGait *gait, const GaitStep *now);
static void ease_phase(HeroGait *gait, float to, float share);
static void sink_hips(HeroGait *gait, const GaitStep *now);
static void hold_hips_down(HeroGait *gait, const GaitStep *now);
static float eased(float from, float to, float share);

void hero_gait_stand(HeroGait *gait, const HeroMotion *motion, const EntitySurroundings *around) {
    hero_gait_stand_as(gait, &HER_BUILD, motion, around);
}

void hero_gait_stand_as(HeroGait *gait, const BodyBuild *build, const HeroMotion *motion,
                        const EntitySurroundings *around) {
    const HeroWalk *walk = gait->walk;
    memset(gait, 0, sizeof *gait);
    gait->walk = walk;
    gait->build = build;
    gait->heading_rad = motion->heading_rad;
    gait->facing_rad = motion->facing_rad;
    const Stride none = stride_at(gait, 0);
    GaitStep now = { motion, around, 0, 0, true, none, none };
    hero_pose_trunk(gait, motion->pos, none);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        hero_foot_stand(gait, &now, side);
        gait->sink_m = fmaxf(gait->sink_m, hero_foot_sink_wanted(gait, &now, side));
    }
    gait->body.joint[JOINT_PELVIS].z -= gait->sink_m;
    gait->hips_m = gait->body.joint[JOINT_PELVIS].z - motion->pos.z;
    hero_pose_limbs(gait);
    skeleton_begin_step(&gait->body);
}

void hero_gait_step(HeroGait *gait, const HeroMotion *motion, const EntitySurroundings *around,
                    float dt_s) {
    assert(isfinite(motion->vel.x + motion->vel.y + motion->pos.z + motion->facing_rad));
    skeleton_begin_step(&gait->body);
    GaitStep now = { .motion = motion,
                     .around = around,
                     .dt_s = dt_s,
                     .speed_mps = vec2_len((Vec2){ motion->vel.x, motion->vel.y }),
                     .creeps = creeps(motion) };
    track_motion(gait, &now);
    now.stride = quick_enough_to_turn(gait, stride_at(gait, now.speed_mps), motion->turn_radps);
    now.stride.rate_hz = fmaxf(now.stride.rate_hz, gait->stance.strides_hz);
    if (gait->stance.lunge_in_s > 0) {
        now.stride.rate_hz = lunge_rate(gait, now.stride);
    }
    /* she does not bounce slower than at the slowest run, or she would fall for longer and deeper
     */
    now.posture =
        stride_at(gait, fmaxf(vec2_len(gait->vel), gait->run * gait_change_mps(gait->build)));
    advance_phase(gait, &now);
    hero_pose_trunk(gait, motion->pos, now.posture);
    sink_hips(gait, &now);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        hero_foot_step(gait, &now, side);
    }
    gait->airborne = !motion->grounded;
    hero_pose_limbs(gait);
}

/* field by field; the joints and axes follow from the rest, and the stance is its owner's */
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
                            gait->hips_m,  gait->strives.x,   gait->strives.y,  gait->climb };
    const uint8_t flags = (uint8_t)(gait->running | gait->airborne << 1);
    if (gait->walk) {
        const float lives[] = { gait->lives_s,    gait->settled,    gait->sways.x,   gait->sways.y,
                                gait->sways_ps.x, gait->sways_ps.y, gait->leads_rad };
        hash = fnv1a_bytes(hash, lives, sizeof lives);
    }
    hash = fnv1a_bytes(hash, state, sizeof state);
    hash = fnv1a_bytes(hash, &flags, sizeof flags);
    if (gait->snow_m > 0) { /* the hashes of walks on bare ground stay as they were */
        hash = fnv1a_bytes(hash, &gait->snow_m, sizeof gait->snow_m);
    }
    if (!gait->gaze.is_led) { /* so that the hashes from before a take could lead her stand */
        return hash;
    }
    const float gaze[] = { gait->gaze.left_rad, gait->gaze.up_rad, gait->look_up_rad };
    return fnv1a_bytes(hash, gaze, sizeof gaze);
}

static void track_motion(HeroGait *gait, const GaitStep *now) {
    const float dt_s = now->dt_s;
    gait->accel =
        vec2_lerp(gait->accel, gait->stance.upright ? (Vec2){ 0, 0 } : push_felt(gait, now),
                  1 - expf(-dt_s / PUSH_EASE_S));
    const float slack_mps = gait->running ? -GAIT_CHANGE_SLACK_MPS : GAIT_CHANGE_SLACK_MPS;
    if (now->motion->grounded) { /* a jumper keeps the gait she jumped with */
        gait->running = now->speed_mps > gait_change_mps(gait->build) + slack_mps;
    }
    gait->run = eased(gait->run, gait->running ? 1 : 0, dt_s / RUN_EASE_S);
    gait->vigour =
        eased(gait->vigour, fminf(now->speed_mps / FULL_WALK_MPS, 1), dt_s / VIGOUR_EASE_S);
    turn_to_face(gait, now);
    if (gait->walk) {
        live_on(gait, now);
    }
    gait->strives = now->motion->strives;
    gait->climb = eased(gait->climb, climb_before(gait, now), dt_s / CLIMB_EASE_S);
}

/* Who sets out or comes to a stop is slow too, but not for long: her stride goes on. */
static bool creeps(const HeroMotion *motion) {
    const Vec2 vel = { motion->vel.x, motion->vel.y };
    const Vec2 soon = vec2_add(vel, vec2_scale(motion->accel_mps2, CREEP_AHEAD_S));
    const float speed_mps = vec2_len(vel);
    return speed_mps < HERO_STILL_MPS || (speed_mps < CREEP_MPS && vec2_len(soon) < CREEP_MPS);
}

static float climb_before(const HeroGait *gait, const GaitStep *now) {
    const HeroMotion *m = now->motion;
    const Vec2 fwd = { cosf(gait->heading_rad), sinf(gait->heading_rad) };
    const float forward_mps = fmaxf(fwd.x * m->vel.x + fwd.y * m->vel.y, 0);
    const float effort = fminf(forward_mps / CLIMB_FULL_MPS + vec2_len(m->strives), 1);
    const float rise_m = terrain_height(now->around->terrain, m->pos.x + fwd.x * CLIMB_FELT_M,
                                        m->pos.y + fwd.y * CLIMB_FELT_M) -
                         terrain_height(now->around->terrain, m->pos.x, m->pos.y);
    return m->grounded ? effort * clampf(rise_m / CLIMB_FELT_M, 0, 1) : 0;
}

static float gait_change_mps(const BodyBuild *build) {
    return sqrtf(GAIT_CHANGE_FROUDE * GRAVITY_MPS2 * build->hip_m);
}

/* Her own speed follows the body's no faster than her shoes could push her. So a body that is
 * stopped or thrown about within one step makes her lean for as long as it would take, and a
 * steady acceleration is felt as it is. */
static Vec2 push_felt(HeroGait *gait, const GaitStep *now) {
    Vec2 vel = { now->motion->vel.x, now->motion->vel.y };
    Vec2 push = vec2_scale(vec2_sub(vel, gait->vel), 1 / SPEED_EASE_S);
    float strength = vec2_len(push);
    if (strength > PUSH_MAX_MPS2) {
        push = vec2_scale(push, PUSH_MAX_MPS2 / strength);
    }
    gait->vel = vec2_add(gait->vel, vec2_scale(push, now->dt_s));
    return push;
}

/* the head is there before the body, as far as a neck turns */
static void turn_to_face(HeroGait *gait, const GaitStep *now) {
    gait->facing_rad = now->motion->facing_rad;
    gait->heading_rad = now->motion->heading_rad;
    const HeroGaze *gaze = &gait->gaze;
    if (gaze->is_led) {
        const float left = clampf(gaze->left_rad, -GAZE_MAX_RAD, GAZE_MAX_RAD);
        const float up = clampf(gaze->up_rad, -GAZE_MAX_UP_RAD, GAZE_MAX_UP_RAD);
        gait->look_rad += closer(left - gait->look_rad, GAZE_EASE_S, GAZE_MAX_RADPS, now->dt_s);
        gait->look_up_rad += closer(up - gait->look_up_rad, GAZE_EASE_S, GAZE_MAX_RADPS, now->dt_s);
        return;
    }
    const float ahead = remainderf(gait->facing_rad - gait->heading_rad, TAU_F);
    const float most = gait->walk ? LOOK_BACK_RAD : LOOK_MAX_RAD;
    const float look = clampf(ahead, -most, most);
    gait->look_rad += closer(look - gait->look_rad, LOOK_EASE_S, LOOK_MAX_RADPS, now->dt_s);
}

/* What goes on in her trunk by itself: a weight on a soft spring that every push of her feet leaves
 * behind, and the breast that turns before the hips do. */
static void live_on(HeroGait *gait, const GaitStep *now) {
    const float dt_s = now->dt_s;
    const bool stands = now->speed_mps < HERO_STILL_MPS;
    gait->lives_s += dt_s;
    gait->settled =
        eased(gait->settled, stands, dt_s / (stands ? SETTLES_EASE_S : SETS_OUT_EASE_S));
    const Vec2 to = vec2_scale(gait->accel, -SWAY_PER_MPS2);
    const Vec2 pull = vec2_scale(vec2_sub(to, gait->sways), SWAY_PER_S * SWAY_PER_S);
    const Vec2 slows = vec2_scale(gait->sways_ps, 2 * SWAY_DAMPS * SWAY_PER_S);
    gait->sways_ps = vec2_add(gait->sways_ps, vec2_scale(vec2_sub(pull, slows), dt_s));
    gait->sways = vec2_add(gait->sways, vec2_scale(gait->sways_ps, dt_s));
    const float gap = remainderf(gait->facing_rad - gait->heading_rad, TAU_F);
    const float leads = gait->stance.upright ? 0 : clampf(LEADS * gap, -LEADS_MAX, LEADS_MAX);
    gait->leads_rad = eased(gait->leads_rad, leads, dt_s / LEADS_EASE_S);
}

/* what a step closes of a gap that eases out, but no faster than `most` a second */
static float closer(float gap, float ease_s, float most, float dt_s) {
    return clampf(gap * (1 - expf(-dt_s / ease_s)), -most * dt_s, most * dt_s);
}

static Stride stride_at(const HeroGait *gait, float speed_mps) {
    const float hip_m = gait->build->hip_m;
    const float froude = speed_mps * speed_mps / (GRAVITY_MPS2 * hip_m);
    const float natural_m =
        STRIDE_OF_LEG * hip_m * powf(froude, STRIDE_FROUDE_POWER) * gait->build->step *
        lerpf(1, gait->stance.slides ? GUARD_STEPS : HAKAMA_STEPS, hero_gait_recorded(gait));
    Stride stride;
    stride.rate_hz = clampf(speed_mps / fmaxf(natural_m, 1e-3f), MIN_STRIDE_HZ, MAX_STRIDE_HZ);
    stride.length_m = speed_mps / stride.rate_hz;
    const float run_duty =
        fminf(RUN_DUTY, RUN_CONTACT_OF_LEG * hip_m / fmaxf(stride.length_m, 1e-3f));
    stride.duty = lerpf(WALK_DUTY, run_duty, gait->run);
    return stride;
}

/* her posture keeps to the steps of her speed */
static Stride quick_enough_to_turn(const HeroGait *gait, Stride stride, float turn_radps) {
    const float step_rad = gait->walk ? PIVOT_RAD : TURN_STEP_RAD;
    const float rate_hz = fminf(fabsf(turn_radps) / (2 * step_rad), TURN_MAX_STRIDE_HZ);
    stride.rate_hz = fmaxf(stride.rate_hz, rate_hz);
    return stride;
}

/* So fast the stride has to go for the right foot, down at phase 0.5, to be there in time. It
 * leaves the ground as late as it can; a left one that is on its way comes down first. */
static float lunge_rate(HeroGait *gait, Stride stride) {
    const float leaves = stride.duty - 0.5f, in_s = gait->stance.lunge_in_s;
    const bool stands = gait->foot[SIDE_LEFT].planted && gait->foot[SIDE_RIGHT].planted;
    if (stands && gait->vigour < LUNGE_VIGOUR) { /* little of her swings with the phase yet */
        gait->phase = leaves - 0.01f;
    }
    if (gait->phase >= 0.5f) {
        return TURN_MAX_STRIDE_HZ;
    }
    const bool waits = gait->foot[SIDE_RIGHT].planted && in_s > LUNGE_SWING_S;
    return waits ? LUNGE_WAITS_HZ : fminf((0.5f - gait->phase) / in_s, TURN_MAX_STRIDE_HZ);
}

/* In the air the stride waits as the next foot is about to strike: that one is ahead and will take
 * her weight, whenever she comes down.
 * Standing with both feet in place, the stride waits just before a foot leaves the ground, so that
 * the first step starts at once: with the foot further back on her way. Hips and arms still swing
 * with the stride while her vigour dies away, so it goes there the slower the more they do.
 * Creeping it is the same: the next step is due when her body has left a foot behind. */
static void advance_phase(HeroGait *gait, const GaitStep *now) {
    if (!now->motion->grounded) {
        const float strike = hero_leading_side(gait) == SIDE_LEFT ? 0 : 0.5f;
        ease_phase(gait, strike, 1 - expf(-now->dt_s / HANG_EASE_S));
        return;
    }
    if (now->creeps && hero_foot_is_home(gait, now, SIDE_LEFT) &&
        hero_foot_is_home(gait, now, SIDE_RIGHT)) {
        Vec3 apart = vec3_sub(gait->foot[SIDE_LEFT].sole, gait->foot[SIDE_RIGHT].sole);
        Vec2 way = { cosf(gait->facing_rad), sinf(gait->facing_rad) };
        bool left_first = apart.x * way.x + apart.y * way.y <= 0;
        const float wait = now->stride.duty - (left_first ? 0 : 0.5f);
        ease_phase(gait, wait, 1 - expf(-now->dt_s / (REST_EASE_S * gait->vigour + 1e-6f)));
        gait->foot[SIDE_LEFT].may_lift = gait->foot[SIDE_RIGHT].may_lift = false;
        gait->foot[left_first ? SIDE_LEFT : SIDE_RIGHT].may_lift = true;
        return;
    }
    gait->phase += now->stride.rate_hz * now->dt_s;
    gait->phase -= floorf(gait->phase);
}

/* the shorter way round */
static void ease_phase(HeroGait *gait, float to, float share) {
    gait->phase += remainderf(to - gait->phase, 1) * share;
    gait->phase -= floorf(gait->phase);
}

/* The hips are as high as the gait asks, less what the feet need: a critically damped spring goes
 * after that, solved exactly, so they never jump whatever her feet do. */
static void sink_hips(HeroGait *gait, const GaitStep *now) {
    float wanted_m = 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        wanted_m = fmaxf(wanted_m, hero_foot_sink_wanted(gait, now, side));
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
static void hold_hips_down(HeroGait *gait, const GaitStep *now) {
    const float asked_m = gait->body.joint[JOINT_PELVIS].z - now->motion->pos.z;
    const float most_m = asked_m - (gait->hips_m - DROP_MAX_MPS * now->dt_s);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Foot *foot = &gait->foot[side];
        const bool carries = !gait->foot[1 - side].planted && gait->run < 0.5f;
        if (!foot->planted || !now->motion->grounded ||
            (hero_foot_is_behind(gait, side) && !carries)) {
            continue;
        }
        const float needed_m = fminf(hero_foot_sink_wanted(gait, now, side), most_m);
        if (needed_m > gait->sink_m) {
            gait->sink_mps =
                fmaxf(gait->sink_mps, HOLD_KICK * (needed_m - gait->sink_m) / now->dt_s);
            gait->sink_m = needed_m;
        }
    }
}

static float eased(float from, float to, float share) {
    return to + (from - to) * expf(-share);
}
