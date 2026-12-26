#include "hero_swim_pose.h"

#include "physics_constants.h"

#define DEG (PI_F / 180)

/* how steep her trunk lies over the surface: gliding, and as her arms pull */
#define GLIDE_HIPS_RAD (15 * DEG)
#define GLIDE_CHEST_RAD (20 * DEG)
#define PULL_HIPS_RAD (24 * DEG)
#define PULL_CHEST_RAD (40 * DEG)
#define TREAD_RAD (80 * DEG)
#define HEAD_RAD (80 * DEG) /* she looks where she swims, and the brim of her hat stays dry */
/* the middle of her skull over the surface */
#define HEAD_GLIDES_M 0.105f
#define HEAD_PULLS_M 0.155f
#define HEAD_TREADS_M 0.20f
#define ROCK_RAD (4 * DEG) /* her hips against her chest, when she treads */
#define WADE_ARMS_FROM_M 0.60f
#define WADE_ARMS_FULL_M 1.00f

/* A place of a limb's end in a stroke: ahead, outward and up, metres, from the middle of her
 * shoulders or from her hip, over level ground. */
typedef struct {
    float at; /* of the stroke, 0..1 */
    Vec3 place;
} StrokeKey;

/* Out and round to under her chin, forward again and a glide. */
static const StrokeKey HANDS[] = {
    { 0.00f, { 0.52f, 0.09f, -0.09f } }, { 0.10f, { 0.51f, 0.12f, -0.10f } },
    { 0.22f, { 0.37f, 0.35f, -0.14f } }, { 0.32f, { 0.13f, 0.38f, -0.25f } },
    { 0.42f, { 0.17f, 0.10f, -0.19f } }, { 0.52f, { 0.34f, 0.08f, -0.10f } },
    { 0.66f, { 0.52f, 0.09f, -0.09f } },
};
/* The heels come up to her seat, turn out, whip round and close; then they trail. */
static const StrokeKey FEET[] = {
    { 0.00f, { -0.79f, 0.03f, -0.13f } }, { 0.28f, { -0.78f, 0.04f, -0.14f } },
    { 0.44f, { -0.37f, 0.13f, -0.20f } }, { 0.51f, { -0.34f, 0.31f, -0.20f } },
    { 0.59f, { -0.60f, 0.38f, -0.19f } }, { 0.68f, { -0.78f, 0.09f, -0.14f } },
    { 0.80f, { -0.79f, 0.03f, -0.12f } },
};
#define KEYS(table) (int32_t)(sizeof(table) / sizeof((table)[0]))

static const Vec3 EASY_ELBOW = { -0.4f, 0.9f, -0.35f }; /* ahead, outward, up */

typedef struct { /* the way she faces over the ground, her left, and up */
    BodyAxes level;
    float stroke, lies, pulls;
} Moment;

static Vec3 key_place(const StrokeKey *keys, int32_t count, float at);
static BodyAxes trunk_axes(const Moment *now, float glides, float pulls, float roll_rad);
static BodyAxes mixed_axes(const BodyAxes *a, const BodyAxes *b, float t);
static void lay_trunk(Skeleton *out, const Moment *now, float level_m, float bob_m);
static void lay_arm(Skeleton *out, const Moment *now, int32_t side);
static void lay_leg(Skeleton *out, const Moment *now, int32_t side);
static void bend_arm(Skeleton *body, int32_t side, Vec3 wrist, Vec3 elbow_to);
static void wade_arms(Skeleton *body, const BodyAxes *level, float share);
static void mix_in(Skeleton *body, const Skeleton *swimmer, float share);

static Vec3 to_side(Vec3 place, int32_t side) {
    place.y *= side_sign(side);
    return place;
}

float hero_swim_takes_arms(const HeroSwim *swim, float feet_m) {
    return fmaxf(swim->share,
                 smoothf(WADE_ARMS_FROM_M, WADE_ARMS_FULL_M, swim->water.level_m - feet_m));
}

void hero_swim_pose(Skeleton *body, const HeroSwim *swim, float heading_rad, float feet_m) {
    const BodyAxes level = body_axes((Vec3){ 0, 0, 1 }, heading_rad, 0);
    const float wades = smoothf(WADE_ARMS_FROM_M, WADE_ARMS_FULL_M, swim->water.level_m - feet_m);
    if (wades > 0 && swim->share < 1) {
        wade_arms(body, &level, wades);
    }
    if (swim->share <= 0) {
        return;
    }
    const float lies = smoothf(0, 1, swim->lies);
    const Moment now = { level, swim->stroke, lies,
                         smoothf(0.12f, 0.34f, swim->stroke) *
                             smoothf(0.60f, 0.42f, swim->stroke) };
    /* on land again the water does not hold her any more: she is at the height she stands at */
    const float bob_m = swim->floats ? hero_swim_bob_m(swim, feet_m) : 0;
    const float level_m = swim->floats ? swim->water.level_m : feet_m + SWIM_DRAFT_M;
    Skeleton swimmer;
    lay_trunk(&swimmer, &now, level_m, bob_m);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        lay_arm(&swimmer, &now, side);
        lay_leg(&swimmer, &now, side);
    }
    mix_in(body, &swimmer, smoothf(0, 1, swim->share));
}

/* smooth through all of them (Catmull and Rom), round and round */
static Vec3 key_place(const StrokeKey *keys, int32_t count, float at) {
    int32_t next = 0;
    while (next < count && keys[next].at <= at) {
        next++;
    }
    StrokeKey key[4];
    for (int32_t i = 0; i < 4; i++) {
        const int32_t nth = next - 2 + i, round = nth < 0 ? -1 : nth >= count ? 1 : 0;
        key[i] = keys[nth - round * count];
        key[i].at += (float)round;
    }
    const float long_ = key[2].at - key[1].at, t = (at - key[1].at) / long_;
    const Vec3 from = vec3_scale(vec3_sub(key[2].place, key[0].place),
                                 long_ / (key[2].at - key[0].at));
    const Vec3 to = vec3_scale(vec3_sub(key[3].place, key[1].place),
                               long_ / (key[3].at - key[1].at));
    const float s = t * t * (3 - 2 * t);
    const Vec3 way = vec3_lerp(key[1].place, key[2].place, s);
    return vec3_add(way, vec3_add(vec3_scale(from, t * (1 - t) * (1 - t)),
                                  vec3_scale(to, -t * t * (1 - t))));
}

static BodyAxes trunk_axes(const Moment *now, float glides, float pulls, float roll_rad) {
    const float steep = lerpf(TREAD_RAD, lerpf(glides, pulls, now->pulls), now->lies);
    const Vec3 up = body_axes_vector(&now->level, (Vec3){ cosf(steep), 0, sinf(steep) });
    return body_axes(up, atan2f(now->level.fwd.y, now->level.fwd.x), roll_rad);
}

static BodyAxes mixed_axes(const BodyAxes *a, const BodyAxes *b, float t) {
    return body_axes_from(vec3_lerp(a->left, b->left, t), vec3_lerp(a->up, b->up, t));
}

/* from her head down: that she keeps where she can breathe */
static void lay_trunk(Skeleton *out, const Moment *now, float level_m, float bob_m) {
    const float rock = ROCK_RAD * sinf(TAU_F * now->stroke) * (1 - now->lies);
    out->pelvis = trunk_axes(now, GLIDE_HIPS_RAD, PULL_HIPS_RAD, rock);
    out->chest = trunk_axes(now, GLIDE_CHEST_RAD, PULL_CHEST_RAD, -rock);
    out->head = trunk_axes(now, HEAD_RAD, HEAD_RAD, 0);
    const Vec3 loin = vec3_norm(vec3_add(out->pelvis.up, out->chest.up));
    Vec3 *joint = out->joint;
    joint[JOINT_PELVIS] = (Vec3){ 0, 0, 0 };
    joint[JOINT_WAIST] = vec3_scale(loin, WAIST_TO_PELVIS_M);
    joint[JOINT_NECK] = vec3_add(joint[JOINT_WAIST], vec3_scale(out->chest.up, WAIST_TO_NECK_M));
    joint[JOINT_HEAD] = vec3_add(joint[JOINT_NECK], vec3_scale(out->head.up, NECK_TO_HEAD_M));
    const float head_m =
        lerpf(HEAD_TREADS_M, lerpf(HEAD_GLIDES_M, HEAD_PULLS_M, now->pulls), now->lies);
    const float up_m = level_m + bob_m + head_m - joint[JOINT_HEAD].z;
    for (int32_t i = JOINT_PELVIS; i <= JOINT_HEAD; i++) {
        joint[i].z += up_m;
    }
}

static Vec3 shoulder_of(const Skeleton *body, int32_t side) {
    const Vec3 at = { 0, side_sign(side) * HALF_SHOULDERS_M,
                      SHOULDER_HEIGHT_M - HIP_HEIGHT_M - WAIST_TO_PELVIS_M - WAIST_TO_NECK_M };
    return vec3_add(body->joint[JOINT_NECK], body_axes_vector(&body->chest, at));
}

static void bend_arm(Skeleton *body, int32_t side, Vec3 wrist, Vec3 elbow_to) {
    const Vec3 shoulder = shoulder_of(body, side);
    const float most_m = 0.98f * (UPPER_ARM_M + FOREARM_M);
    const Vec3 reach = vec3_sub(wrist, shoulder);
    const float far_m = vec3_len(reach);
    wrist = far_m > most_m ? vec3_add(shoulder, vec3_scale(reach, most_m / far_m)) : wrist;
    const Vec3 elbow =
        limb_middle_joint(shoulder, wrist, (LimbLengths){ UPPER_ARM_M, FOREARM_M }, elbow_to);
    body->joint[joint_of(JOINT_SHOULDER, side)] = shoulder;
    body->joint[joint_of(JOINT_ELBOW, side)] = elbow;
    body->joint[joint_of(JOINT_WRIST, side)] = wrist;
    body->joint[joint_of(JOINT_HAND, side)] =
        vec3_add(wrist, vec3_scale(vec3_norm(vec3_sub(wrist, elbow)), HAND_M));
}

static void lay_arm(Skeleton *out, const Moment *now, int32_t side) {
    const float turn = TAU_F * now->stroke;
    const Vec3 strokes = key_place(HANDS, KEYS(HANDS), now->stroke);
    /* flat hands to and fro, close under the surface */
    const Vec3 treads = { 0.33f + 0.03f * cosf(turn), 0.22f + 0.13f * sinf(turn),
                          -0.19f + 0.03f * cosf(2 * turn) };
    const Vec3 place = to_side(vec3_lerp(treads, strokes, now->lies), side);
    const Vec3 middle = vec3_scale(vec3_add(shoulder_of(out, 0), shoulder_of(out, 1)), 0.5f);
    /* in the pull the elbows are out and high: the forearm is the blade of the oar */
    const Vec3 elbow = vec3_lerp(EASY_ELBOW, (Vec3){ -0.3f, 1, 0.25f }, now->lies);
    bend_arm(out, side, vec3_add(middle, body_axes_vector(&now->level, place)),
             body_axes_vector(&now->level, to_side(elbow, side)));
}

static void lay_leg(Skeleton *out, const Moment *now, int32_t side) {
    const float turn = TAU_F * now->stroke + (side == SIDE_LEFT ? 0 : PI_F);
    const Vec3 strokes = key_place(FEET, KEYS(FEET), now->stroke);
    /* each foot goes round by itself, one after the other: the legs of a water polo player */
    const Vec3 treads = { 0.06f + 0.11f * cosf(turn), 0.13f + 0.09f * sinf(turn),
                          -0.55f + 0.08f * sinf(turn) };
    const Vec3 place = to_side(vec3_lerp(treads, strokes, now->lies), side);
    const Vec3 hip = vec3_add(out->joint[JOINT_PELVIS],
                              vec3_scale(out->pelvis.left, side_sign(side) * HALF_HIPS_M));
    const Vec3 ankle = vec3_add(hip, body_axes_vector(&now->level, place));
    /* the knees down and out while she lies, forward while she treads */
    const Vec3 pole = vec3_lerp((Vec3){ 1, 0.5f, 0.2f }, (Vec3){ 0.35f, 0.45f, -1 }, now->lies);
    const Vec3 knee =
        limb_middle_joint(hip, ankle, (LimbLengths){ THIGH_M, SHANK_M },
                          body_axes_vector(&now->level, to_side(pole, side)));
    out->joint[joint_of(JOINT_HIP, side)] = hip;
    out->joint[joint_of(JOINT_KNEE, side)] = knee;
    out->joint[joint_of(JOINT_ANKLE, side)] = ankle;
    /* stretched, but for the whip of the kick, when the soles push */
    const float hooks = lerpf(0.55f, smoothf(0.40f, 0.50f, now->stroke) *
                                         smoothf(0.68f, 0.58f, now->stroke), now->lies);
    const Vec3 shank = vec3_norm(vec3_sub(ankle, knee));
    const Vec3 out_ = body_axes_vector(&now->level, to_side((Vec3){ 0.5f, 0.8f, -0.1f }, side));
    const Vec3 toes = vec3_norm(vec3_lerp(shank, out_, hooks));
    const Vec3 sole = vec3_norm(vec3_sub(shank, vec3_scale(toes, 0.98f * vec3_dot(shank, toes))));
    const Vec3 ball = vec3_add(ankle, vec3_add(vec3_scale(toes, BALL_AHEAD_M),
                                               vec3_scale(sole, 0.5f * ANKLE_HEIGHT_M)));
    out->joint[joint_of(JOINT_BALL, side)] = ball;
    out->joint[joint_of(JOINT_TOE, side)] =
        vec3_add(ball, vec3_scale(toes, TOE_AHEAD_M - BALL_AHEAD_M));
}

/* out to both sides and up: nobody drags her sleeves through the water who can help it */
static void wade_arms(Skeleton *body, const BodyAxes *level, float share) {
    const Vec3 middle = vec3_scale(vec3_add(shoulder_of(body, 0), shoulder_of(body, 1)), 0.5f);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        /* as she goes they sway against her legs, and never both alike */
        const Vec3 swings = body->joint[joint_of(JOINT_ANKLE, side)];
        const float ahead_m =
            vec3_dot(vec3_sub(swings, body->joint[JOINT_PELVIS]), level->fwd);
        const Vec3 raised = { 0.25f - 0.25f * ahead_m, 0.33f + 0.06f * ahead_m,
                              -0.20f - 0.20f * ahead_m };
        const Vec3 wrist = vec3_add(middle, body_axes_vector(level, to_side(raised, side)));
        bend_arm(body, side, vec3_lerp(body->joint[joint_of(JOINT_WRIST, side)], wrist, share),
                 body_axes_vector(level, to_side(EASY_ELBOW, side)));
    }
}

/* Trunk, wrists and ankles go over from one posture to the other; elbows and knees follow, so no
 * bone changes its length. */
static void mix_in(Skeleton *body, const Skeleton *swimmer, float share) {
    body->pelvis = mixed_axes(&body->pelvis, &swimmer->pelvis, share);
    body->chest = mixed_axes(&body->chest, &swimmer->chest, share);
    body->head = mixed_axes(&body->head, &swimmer->head, share);
    Vec3 *joint = body->joint;
    /* the swimmer was laid round the upright of her Entity: x and y of her hips are the gait's */
    const Vec3 at = { joint[JOINT_PELVIS].x, joint[JOINT_PELVIS].y, 0 };
    joint[JOINT_PELVIS].z = lerpf(joint[JOINT_PELVIS].z, swimmer->joint[JOINT_PELVIS].z, share);
    const Vec3 loin = vec3_norm(vec3_add(body->pelvis.up, body->chest.up));
    joint[JOINT_WAIST] = vec3_add(joint[JOINT_PELVIS], vec3_scale(loin, WAIST_TO_PELVIS_M));
    joint[JOINT_NECK] = vec3_add(joint[JOINT_WAIST], vec3_scale(body->chest.up, WAIST_TO_NECK_M));
    joint[JOINT_HEAD] = vec3_add(joint[JOINT_NECK], vec3_scale(body->head.up, NECK_TO_HEAD_M));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Joint wrist = joint_of(JOINT_WRIST, side), ankle = joint_of(JOINT_ANKLE, side);
        const Joint elbow = joint_of(JOINT_ELBOW, side), shoulder = joint_of(JOINT_SHOULDER, side);
        const Vec3 elbow_to =
            vec3_sub(vec3_lerp(joint[elbow], vec3_add(at, swimmer->joint[elbow]), share),
                     vec3_lerp(joint[shoulder], vec3_add(at, swimmer->joint[shoulder]), share));
        /* a straight arm does not tell which way it bends: back */
        bend_arm(body, side, vec3_lerp(joint[wrist], vec3_add(at, swimmer->joint[wrist]), share),
                 vec3_sub(elbow_to, vec3_scale(body->chest.fwd, 0.05f)));
        const Joint knee = joint_of(JOINT_KNEE, side), hip = joint_of(JOINT_HIP, side);
        const Vec3 old_ankle = joint[ankle];
        /* a straight leg does not tell which way it bends: forward of her hips */
        Vec3 pole = vec3_sub(vec3_lerp(joint[knee], vec3_add(at, swimmer->joint[knee]), share),
                                   vec3_lerp(joint[hip], vec3_add(at, swimmer->joint[hip]), share));
        pole = vec3_add(pole, vec3_scale(body->pelvis.fwd, 0.05f));
        joint[hip] = vec3_add(joint[JOINT_PELVIS],
                              vec3_scale(body->pelvis.left, side_sign(side) * HALF_HIPS_M));
        Vec3 leg = vec3_sub(vec3_lerp(old_ankle, vec3_add(at, swimmer->joint[ankle]), share),
                            joint[hip]);
        const float most_m = 0.995f * (THIGH_M + SHANK_M), far_m = vec3_len(leg);
        leg = far_m > most_m ? vec3_scale(leg, most_m / far_m) : leg;
        joint[ankle] = vec3_add(joint[hip], leg);
        joint[knee] =
            limb_middle_joint(joint[hip], joint[ankle], (LimbLengths){ THIGH_M, SHANK_M }, pole);
        for (int32_t i = 0; i < 2; i++) { /* the foot, as it lies to its ankle */
            const Joint part = joint_of(i == 0 ? JOINT_BALL : JOINT_TOE, side);
            joint[part] = vec3_add(joint[ankle], vec3_lerp(vec3_sub(joint[part], old_ankle),
                                                           vec3_sub(swimmer->joint[part],
                                                                    swimmer->joint[ankle]),
                                                           share));
        }
    }
}
