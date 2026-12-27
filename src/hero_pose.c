#include "hero_pose.h"

#include "hero_shape.h"
#include "physics_constants.h"

#define DEG (PI_F / 180)

/* The pelvis, of 20 young women walking (PMC6335661, 1.32 m/s): it drops 5.5 degrees to each
 * side and turns 8. */
#define PELVIS_ROLL_RAD (5.5f * DEG)
#define PELVIS_YAW_RAD (8 * DEG)
#define PELVIS_SWAY_M 0.02f /* to each side, over the leg that carries */
#define VAULT_SHARE 0.7f    /* of a stiff-legged pendulum's rise and fall: knee and ankle give */
#define LONGEST_WALK_STEP_M 0.82f /* where she starts to run; longer ones are a runner's */
#define WALK_KNEE_GIVE_M 0.005f   /* a walking knee is never quite straight */
#define HAKAMA_LOWER_M 0.025f     /* TASTE: walking as recorded, but on softer knees */
#define BREATH_S 3.6f
#define BREATH_LEAN 0.04f     /* TASTE: the breast comes up with every breath, */
#define BREATH_LIFTS_M 0.024f /* and the shoulders with it, */
#define BREATH_OPENS 0.12f    /* which go back a little */
#define GLANCE_RAD 0.44f      /* TASTE: standing, she looks from one side to the other */
#define GLANCE_S 5.8f
#define GLANCE_ON_GUARD 0.3f /* of it: she keeps him in sight */
/* and the way she looks her head is not still: it goes on a little, and the chin up and down */
#define LOOKS_ON_RAD 0.22f
#define LOOKS_ON_S 2.7f
#define CHIN_LIFTS 0.12f /* tangent */
#define CHIN_S 4.3f
#define BREAST_FOLLOWS 0.22f /* of the glance, so much later: */
#define BREAST_LATER_S 0.35f
/* Her weight goes over to one leg: that hip comes up, her shoulders tilt the other way, and her
 * head stays over her feet. For every metre that her hips go aside: */
#define HIP_COMES_UP_RAD 2.0f
#define SHOULDERS_TILT_RAD 1.5f
#define SPINE_LEANS_BACK 1.5f /* tangent */
#define TURN_SINK 0.11f    /* metres per radian: her knees give as she turns on them */
#define HIPS_LEAD 0.35f    /* of what the breast does in a turn */
#define RUN_LOWER_M 0.065f /* the hips as a running foot comes down, against standing */
/* The chest turns and tilts the other way, so the head stays level. */
#define CHEST_YAW_RAD (6 * DEG)
#define CHEST_ROLL_RAD (3 * DEG)
#define RUN_CHEST_YAW_RAD (11 * DEG)

/* standing: her weight on the right leg, the left one eased */
#define REST_SHIFT_M 0.030f
#define REST_ROLL_RAD (-4 * DEG)
#define REST_CHEST_ROLL_RAD (-3 * DEG) /* against it: the shoulders stay nearly level */

#define WALK_LEAN 0.035f /* tangents, forward */
#define RUN_LEAN 0.14f
/* Speeding up at a needs the feet a / g of her height behind her centre of mass. The feet are put
 * down there; the trunk leans with it, but by less than the line from feet to head. */
#define PUSH_LEAN_SHARE 0.6f
#define LEAN_MAX 0.32f
/* Up a slope she bends forward and her knees; held up she leans in and has her hands before her. */
#define CLIMB_LEAN_SHARE 0.9f /* of the slope */
#define CLIMB_LEAN_MAX 0.50f
#define CLIMB_SINK_M 0.08f /* at a slope of 1 */
#define STRIVE_LEAN 0.06f  /* no more: a wall is before her breast */
#define PELVIS_LEAN_SHARE 0.5f
#define BOW_PELVIS_SHARE 0.6f /* the rest is in the small of the back */
#define BOW_HIPS_BACK_M 0.14f /* at a right angle: the weight stays over the feet */
#define HEAD_LEAN_SHARE 0.3f
#define HAND_LAGS 0.10f   /* of a stride: a loose hand points where the forearm did before */
#define HAND_DROOPS 0.15f /* tangent: and hangs from the wrist */

typedef struct {
    float shoulder_rad, shoulder_swing_rad; /* the upper arm's middle and swing, forward above 0 */
    float elbow_rad, elbow_swing_rad; /* the elbow's bend behind, and how much more in front */
    float away, across; /* tangents: the elbow out from the body, the hand in across it */
} ArmSwing;

static const ArmSwing STAND_ARM = { 0.02f, 0, 0.26f, 0, 0.18f, 0.09f };
static const ArmSwing WALK_ARM = { -0.10f, 0.40f, 0.22f, 0.36f, 0.17f, 0.11f };
static const ArmSwing PUSH_ARM = { -0.80f, 0, 2.60f, 0, 0.17f, 0.05f };
static const ArmSwing RUN_ARM = { -0.30f, 0.66f, 1.35f, 0.35f, 0.26f, 0.42f };

static float go_by_recorded(const HeroGait *gait, WalkMoment *swing);
static float breath(const HeroGait *gait);
static float glance_rad(const HeroGait *gait, float lives_s);
static float wanders(const HeroGait *gait, float every_s);
static float vault_m(const BodyBuild *build, float step_m);
static float bounce_m(float step_phase, Stride stride);
static void pose_leg(HeroGait *gait, int32_t side);
static void pose_arm(HeroGait *gait, int32_t side);
static void arm_ways(const HeroGait *gait, int32_t side, float phase, Vec3 *upper, Vec3 *fore);
static Vec3 arm_direction(const BodyAxes *chest, float forward_rad, float left);
static ArmSwing arm_swing_mix(ArmSwing a, ArmSwing b, float t);

/* The left heel strikes at phase 0, so cos is +1 with the left leg ahead, and sin is +1 while the
 * left leg carries. */
void hero_pose_trunk(HeroGait *gait, Vec3 at, Stride stride) {
    Skeleton *body = &gait->body;
    const HeroStance *stance = &gait->stance;
    const float ahead = cosf(TAU_F * gait->phase) * gait->vigour;
    const float over_left = sinf(TAU_F * gait->phase) * gait->vigour;
    const float rest = 1 - gait->vigour;
    const float walk = 1 - gait->run;
    Vec2 facing = { cosf(gait->heading_rad), sinf(gait->heading_rad) };
    Vec2 lean =
        vec2_scale(facing, lerpf(WALK_LEAN, RUN_LEAN, gait->run) * gait->vigour + stance->lean);
    lean = vec2_add(lean, vec2_scale(gait->accel, PUSH_LEAN_SHARE / GRAVITY_MPS2));
    float steepness = vec2_len(lean);
    const float most = fmaxf(LEAN_MAX, stance->lean); /* what she does on purpose may be more */
    if (steepness > most) {
        lean = vec2_scale(lean, most / steepness);
    }
    lean = vec2_add(lean, vec2_scale(gait->strives, STRIVE_LEAN));
    lean =
        vec2_add(lean, vec2_scale(facing, fminf(CLIMB_LEAN_SHARE * gait->climb, CLIMB_LEAN_MAX)));

    WalkMoment swing = { .pelvis_yaw = -PELVIS_YAW_RAD * ahead,
                         .pelvis_roll = PELVIS_ROLL_RAD * over_left,
                         .chest_yaw = lerpf(CHEST_YAW_RAD, RUN_CHEST_YAW_RAD, gait->run) * ahead,
                         .chest_roll = -CHEST_ROLL_RAD * over_left * walk,
                         .sway_m = PELVIS_SWAY_M * over_left * walk };
    if (gait->walk) {
        const float aside_m = go_by_recorded(gait, &swing);
        const Vec2 left = { -facing.y, facing.x };
        lean = vec2_add(lean, vec2_scale(left, -SPINE_LEANS_BACK * aside_m));
        lean = vec2_add(lean, gait->sways);
        lean = vec2_add(lean, vec2_scale(facing, -BREATH_LEAN * breath(gait)));
    }
    const Vec2 bow = vec2_scale(facing, tanf(stance->bow_rad));
    float roll = swing.pelvis_roll + REST_ROLL_RAD * rest;
    float yaw = stance->pelvis_rad + swing.pelvis_yaw;
    Vec3 up = { lean.x * PELVIS_LEAN_SHARE + bow.x * BOW_PELVIS_SHARE,
                lean.y * PELVIS_LEAN_SHARE + bow.y * BOW_PELVIS_SHARE, 1 };
    body->pelvis = body_axes(up, gait->heading_rad + yaw, roll);

    float chest_yaw = stance->chest_rad + swing.chest_yaw * (1 - stance->steady);
    float chest_roll = swing.chest_roll - REST_CHEST_ROLL_RAD * rest;
    body->chest = body_axes((Vec3){ lean.x + bow.x, lean.y + bow.y, 1 },
                            gait->heading_rad + chest_yaw, chest_roll);

    Vec3 head_up = { lean.x * HEAD_LEAN_SHARE + bow.x, lean.y * HEAD_LEAN_SHARE + bow.y, 1 };
    const float looks = gait->heading_rad + gait->look_rad + glance_rad(gait, gait->lives_s) +
                        LOOKS_ON_RAD * wanders(gait, LOOKS_ON_S);
    const float back = tanf(gait->look_up_rad) + CHIN_LIFTS * wanders(gait, CHIN_S);
    head_up.x -= back * cosf(looks);
    head_up.y -= back * sinf(looks);
    body->head = body_axes(head_up, looks, 0);

    float sway_m = swing.sway_m - REST_SHIFT_M * rest;
    float hips_m = hero_pose_hip_height(gait, stride, gait->phase) - stance->sink_m -
                   CLIMB_SINK_M * gait->climb - TURN_SINK * fabsf(gait->leads_rad);
    const float back_m = BOW_HIPS_BACK_M * sinf(stance->bow_rad) + stance->back_m;
    body->joint[JOINT_PELVIS] =
        (Vec3){ at.x - facing.y * sway_m - facing.x * back_m,
                at.y + facing.x * sway_m - facing.y * back_m, at.z + hips_m };
}

/* what of the swing is a walker's becomes the recorded one; returns how far to her left her hips
 * are as she stands */
static float go_by_recorded(const HeroGait *gait, WalkMoment *swing) {
    const WalkMoment real = hero_walk_at(gait->walk, gait->phase);
    const float share = hero_gait_recorded(gait), full = gait->vigour;
    swing->pelvis_yaw = lerpf(swing->pelvis_yaw, full * real.pelvis_yaw, share);
    swing->pelvis_roll = lerpf(swing->pelvis_roll, full * real.pelvis_roll, share);
    swing->chest_yaw = lerpf(swing->chest_yaw, full * real.chest_yaw, share);
    swing->chest_roll = lerpf(swing->chest_roll, full * real.chest_roll, share);
    swing->sway_m = lerpf(swing->sway_m, full * real.sway_m, share);
    /* standing: with the sword in both hands she keeps stiller */
    const WalkMoment idle = hero_rest_at(gait->walk, gait->lives_s);
    const float rests = (1 - full) * gait->settled * (1 - 0.5f * gait->stance.steady);
    swing->pelvis_yaw += rests * idle.pelvis_yaw + HIPS_LEAD * gait->leads_rad;
    const float aside_m = rests * idle.sway_m;
    swing->pelvis_roll += rests * idle.pelvis_roll + HIP_COMES_UP_RAD * aside_m;
    swing->chest_yaw += rests * idle.chest_yaw + gait->leads_rad +
                        BREAST_FOLLOWS * glance_rad(gait, gait->lives_s - BREAST_LATER_S);
    swing->chest_roll += rests * idle.chest_roll - SHOULDERS_TILT_RAD * aside_m;
    swing->sway_m += aside_m;
    return aside_m;
}

/* -1 out .. 1 in, deeper with the sword drawn; only who learnt from people breathes */
static float breath(const HeroGait *gait) {
    return gait->walk ? sinf(TAU_F * gait->lives_s / BREATH_S) * (1 - gait->vigour) *
                            (1 + 0.5f * gait->stance.steady)
                      : 0;
}

/* a look to one side, held, and to the other: eyes and head go in jumps, not evenly */
static float glance_rad(const HeroGait *gait, float lives_s) {
    if (!gait->walk) {
        return 0;
    }
    const float to_left = shape_smooth(-0.35f, 0.35f, sinf(TAU_F * lives_s / GLANCE_S));
    return GLANCE_RAD * (to_left - 0.5f) * gait->settled *
           lerpf(1, GLANCE_ON_GUARD, gait->stance.steady);
}

/* -1 .. 1 to and fro, no two times alike; still while she walks, less so on guard */
static float wanders(const HeroGait *gait, float every_s) {
    if (!gait->walk) {
        return 0;
    }
    const float turn = TAU_F * gait->lives_s / every_s;
    return sinf(turn + 1.3f * sinf(0.37f * turn)) * gait->settled *
           lerpf(1, GLANCE_ON_GUARD, gait->stance.steady);
}

Vec3 hero_pose_hip(const HeroGait *gait, int32_t side) {
    const Skeleton *body = &gait->body;
    return vec3_add(body->joint[JOINT_PELVIS],
                    vec3_scale(body->pelvis.left, side_sign(side) * gait->build->half_hips_m));
}

void hero_pose_limbs(HeroGait *gait) {
    const BodyBuild *build = gait->build;
    Skeleton *body = &gait->body;
    Vec3 *joint = body->joint;
    Vec3 loin = vec3_norm(vec3_add(body->pelvis.up, body->chest.up));
    joint[JOINT_WAIST] = vec3_add(joint[JOINT_PELVIS], vec3_scale(loin, build->to_waist_m));
    joint[JOINT_NECK] = vec3_add(joint[JOINT_WAIST], vec3_scale(body->chest.up, build->to_neck_m));
    joint[JOINT_HEAD] = vec3_add(joint[JOINT_NECK], vec3_scale(body->head.up, build->to_head_m));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        pose_leg(gait, side);
        pose_arm(gait, side);
    }
}

float hero_pose_hip_height(const HeroGait *gait, Stride stride, float phase) {
    /* 0 as a foot comes down, 0.5 halfway to the next */
    const float step_phase = 2 * phase - floorf(2 * phase);
    const float mid_stance = stride.duty; /* in steps: half the stance, which is 2 * duty steps */
    float vault = vault_m(gait->build, fminf(stride.length_m / 2, LONGEST_WALK_STEP_M));
    float walk = -WALK_KNEE_GIVE_M - vault * 0.5f * (1 - cosf(TAU_F * (step_phase - mid_stance)));
    if (gait->walk) {
        walk = hero_walk_at(gait->walk, phase).rise_m - HAKAMA_LOWER_M;
    }
    float run = -RUN_LOWER_M + bounce_m(step_phase, stride);
    return gait->build->hip_m + lerpf(walk, run, gait->run) * gait->vigour;
}

/* Inverted pendulum: the hips ride on the straight leg from one step to the next, and fall
 * l - sqrt(l^2 - (step / 2)^2) from its top to the change of legs. */
static float vault_m(const BodyBuild *build, float step_m) {
    const float half_m = fminf(step_m / 2, build->hip_m);
    return VAULT_SHARE * (build->hip_m - sqrtf(build->hip_m * build->hip_m - half_m * half_m));
}

/* Spring and mass: on the ground the leg pushes with a half sine that carries her weight over the
 * whole step, in the air she falls freely. This is that force integrated twice: the height
 * against the moment the foot comes down (step_phase 0) and leaves (contact). */
static float bounce_m(float step_phase, Stride stride) {
    const float step_s = 0.5f / stride.rate_hz;
    const float contact_s = stride.duty / stride.rate_hz;
    const float flight_s = step_s - contact_s;
    const float t = step_phase * step_s;
    const float leave_mps = 0.5f * GRAVITY_MPS2 * flight_s;
    if (t > contact_s) {
        const float in_air_s = t - contact_s;
        return leave_mps * in_air_s - 0.5f * GRAVITY_MPS2 * in_air_s * in_air_s;
    }
    const float push = 0.5f * step_s * (t - contact_s / PI_F * sinf(PI_F * t / contact_s));
    return -leave_mps * t + GRAVITY_MPS2 * (push - 0.5f * t * t);
}

static void pose_leg(HeroGait *gait, int32_t side) {
    const BodyBuild *build = gait->build;
    Skeleton *body = &gait->body;
    const Foot *foot = &gait->foot[side];
    Vec3 hip = hero_pose_hip(gait, side);
    Vec3 toes = { cosf(foot->heading_rad), sinf(foot->heading_rad), 0 };
    /* forwards, a third of the way to where the toes point, even when she spins on that foot */
    Vec3 knees_to = vec3_add(toes, vec3_scale(body->pelvis.fwd, 2));
    body->joint[joint_of(JOINT_HIP, side)] = hip;
    body->joint[joint_of(JOINT_KNEE, side)] = limb_middle_joint(
        hip, foot->ankle, (LimbLengths){ build->thigh_m, build->shank_m }, knees_to);
    body->joint[joint_of(JOINT_ANKLE, side)] = foot->ankle;
    float c = cosf(foot->pitch_rad), s = sinf(foot->pitch_rad);
    Vec3 ball = vec3_scale(toes, build->ball_ahead_m * c + build->ankle_m * s);
    ball.z = build->ball_ahead_m * s - build->ankle_m * c;
    body->joint[joint_of(JOINT_BALL, side)] = vec3_add(foot->ankle, ball);
    /* the toes are in line with a foot that is toes up, and stay level when the heel rises */
    Vec3 tip = vec3_scale(toes, foot->pitch_rad > 0 ? c : 1);
    tip.z = foot->pitch_rad > 0 ? s : 0;
    body->joint[joint_of(JOINT_TOE, side)] =
        vec3_add(body->joint[joint_of(JOINT_BALL, side)],
                 vec3_scale(tip, build->toe_ahead_m - build->ball_ahead_m));
}

static void pose_arm(HeroGait *gait, int32_t side) {
    const BodyBuild *build = gait->build;
    Skeleton *body = &gait->body;
    const BodyAxes *chest = &body->chest;
    Vec3 upper, fore, then, was;
    arm_ways(gait, side, gait->phase, &upper, &fore);
    arm_ways(gait, side, gait->phase - HAND_LAGS, &then, &was);
    const Vec3 fingers = vec3_norm(vec3_sub(was, vec3_scale(chest->up, HAND_DROOPS)));
    const float up_m = build->shoulder_over_neck_m + BREATH_LIFTS_M * breath(gait);
    const float back_m = BREATH_OPENS * breath(gait) * build->half_shoulders_m;
    const Vec3 out = { -back_m, side_sign(side) * build->half_shoulders_m, up_m };
    Vec3 shoulder = vec3_add(body->joint[JOINT_NECK], body_axes_vector(chest, out));
    Vec3 elbow = vec3_add(shoulder, vec3_scale(upper, build->upper_arm_m));
    Vec3 wrist = vec3_add(elbow, vec3_scale(fore, build->forearm_m));
    body->hand[side].share = 0;
    body->joint[joint_of(JOINT_SHOULDER, side)] = shoulder;
    body->joint[joint_of(JOINT_ELBOW, side)] = elbow;
    body->joint[joint_of(JOINT_WRIST, side)] = wrist;
    body->joint[joint_of(JOINT_HAND, side)] = vec3_add(wrist, vec3_scale(fingers, build->hand_m));
}

/* the arm is furthest back when the heel of the same side strikes, and bends as it comes forward */
static void arm_ways(const HeroGait *gait, int32_t side, float phase, Vec3 *upper, Vec3 *fore) {
    const BodyAxes *chest = &gait->body.chest;
    const float out = side_sign(side);
    ArmSwing arm = arm_swing_mix(arm_swing_mix(STAND_ARM, WALK_ARM, gait->vigour), RUN_ARM,
                                 gait->run * gait->vigour);
    arm = arm_swing_mix(arm, PUSH_ARM, vec2_len(gait->strives));
    const float swing = -out * cosf(TAU_F * phase);
    const float shoulder_rad = arm.shoulder_rad + arm.shoulder_swing_rad * swing;
    const float elbow_rad = arm.elbow_rad + arm.elbow_swing_rad * 0.5f * (1 + swing);
    *upper = arm_direction(chest, shoulder_rad, out * arm.away);
    *fore = arm_direction(chest, shoulder_rad + elbow_rad, -out * arm.across);
    if (gait->walk) {
        const WalkMoment walks = hero_walk_at(gait->walk, phase),
                         runs = hero_run_at(gait->walk, phase);
        const WalkMoment idle = hero_rest_at(gait->walk, gait->lives_s);
        const Vec3 real_upper = vec3_lerp(walks.upper[side], runs.upper[side], gait->run),
                   real_fore = vec3_lerp(walks.fore[side], runs.fore[side], gait->run);
        const Vec3 upper_now = vec3_lerp(idle.upper[side], real_upper, gait->vigour);
        const Vec3 fore_now = vec3_lerp(idle.fore[side], real_fore, gait->vigour);
        const float strives = fminf(vec2_len(gait->strives), 1);
        *upper = vec3_norm(vec3_lerp(body_axes_vector(chest, upper_now), *upper, strives));
        *fore = vec3_norm(vec3_lerp(body_axes_vector(chest, fore_now), *fore, strives));
    }
}

/* hanging down at 0, straight ahead at a quarter turn */
static Vec3 arm_direction(const BodyAxes *chest, float forward_rad, float left) {
    return vec3_norm(
        body_axes_vector(chest, (Vec3){ sinf(forward_rad), left, -cosf(forward_rad) }));
}

static ArmSwing arm_swing_mix(ArmSwing a, ArmSwing b, float t) {
    return (ArmSwing){ lerpf(a.shoulder_rad, b.shoulder_rad, t),
                       lerpf(a.shoulder_swing_rad, b.shoulder_swing_rad, t),
                       lerpf(a.elbow_rad, b.elbow_rad, t),
                       lerpf(a.elbow_swing_rad, b.elbow_swing_rad, t),
                       lerpf(a.away, b.away, t),
                       lerpf(a.across, b.across, t) };
}
