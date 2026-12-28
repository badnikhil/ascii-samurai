#include "ride.h"

#include "fnv.h"
#include "hero_shape.h"
#include "physics_constants.h"
#include "spring.h"

#define MOUNTS_WITHIN_M 2.8f
#define BESIDE_AHEAD_M 0.20f /* of the middle of its trunk */
#define BESIDE_LEFT_M 0.64f
#define BESIDE_FACES_RAD (-1.40f) /* against its heading: she looks at the saddle */
#define CUTS_ASIDE_RAD (-0.95f)
/* She shoots with her breast so far to the right of the arrow; what archery_stance adds comes on
 * top. Her waist lets her go farther to her left, and over the horse's rump, than to her right: what
 * is behind her on her right she turns to over her left side. */
#define BREAST_OFF_ARROW_RAD (-0.80f)
#define TURNS_LEFT_RAD 2.45f
#define TURNS_RIGHT_RAD (-0.90f)
#define BEHIND_RIGHT_RAD (-2.3f)
/* over a jump: her breast goes down to its neck as it climbs, and back as it comes down */
#define GATHERS_LEAN 0.34f
#define CLIMBS_LEAN 0.80f
#define COMES_DOWN_LEAN (-0.12f)
#define LANDS_LEAN 0.02f
#define REFUSED_LEAN (-0.30f)
#define JUMP_RISES_M 0.10f
#define JUMP_GIVES_M 0.12f
#define BACK_RAD 2.0f /* keys that point farther round than this ask it to slow down */
#define SLOWS_EVERY_S 0.7f
#define STANDS_MPS 0.35f
#define KEY_LEAST 0.2f
#define DOWN_SPEED 1.15f
#define PELVIS_OVER_SEAT_M 0.115f
#define POSTS_M 0.075f /* so high she rises in a trot, every second beat */
#define GALLOP_RISES_M 0.055f
#define SWINGS_RAD 0.09f    /* cantering and galloping her trunk goes to and fro with the stride, */
#define SWINGS_M 0.030f     /* and her hips in the saddle */
#define GIVES_M 0.045f      /* so far her hands go with its head */
#define LAYS_ON_HER_S 0.45f /* from how she stood to the first posture of the way up */
#define LANDS_S 0.95f
#define PALM_M (0.55f * HAND_M)
#define LADEN_RAD 0.07f

/* The way up on the left side; on the right one it is the same in a mirror. Metres from the ground
 * under the middle of the horse: ahead, left, up. */
typedef struct {
    float at_s;
    Vec3 pelvis;
    float yaw_rad, lean; /* against its heading; tangent, forwards */
    Vec3 left_sole, right_sole;
} MountKey;
#define SEAT_Z (HORSE_WITHERS_M + PELVIS_OVER_SEAT_M)
/* the places of horse_stirrup */
#define IN_LEFT { HORSE_STIRRUP_AHEAD * HORSE_WITHERS_M, HORSE_STIRRUP_ASIDE * HORSE_WITHERS_M, \
                  HORSE_STIRRUP_UP * HORSE_WITHERS_M }
#define IN_RIGHT { HORSE_STIRRUP_AHEAD * HORSE_WITHERS_M, -HORSE_STIRRUP_ASIDE * HORSE_WITHERS_M, \
                   HORSE_STIRRUP_UP * HORSE_WITHERS_M }
static const MountKey WAY_UP[] = {
    { 0.00f, { 0.20f, 0.62f, 0.86f }, -1.40f, 0.05f, { 0.29f, 0.60f, 0 }, { 0.11f, 0.64f, 0 } },
    { 0.45f, { 0.20f, 0.60f, 0.86f }, -1.40f, 0.10f, { 0.29f, 0.60f, 0 }, { 0.11f, 0.64f, 0 } },
    { 0.70f, { 0.14f, 0.62f, 0.87f }, -1.40f, 0.00f, { 0.30f, 0.52f, 0.45f }, { 0.11f, 0.64f, 0 } },
    { 1.00f, { 0.13f, 0.58f, 0.85f }, -1.35f, 0.08f, IN_LEFT, { 0.11f, 0.64f, 0 } },
    { 1.25f, { 0.12f, 0.53f, 0.82f }, -1.30f, 0.26f, IN_LEFT, { 0.10f, 0.63f, 0.01f } },
    { 1.65f, { 0.11f, 0.42f, 1.28f }, -1.20f, 0.42f, IN_LEFT, { -0.02f, 0.56f, 0.42f } },
    { 1.95f, { 0.08f, 0.30f, 1.50f }, -0.90f, 0.55f, IN_LEFT, { -0.42f, 0.34f, 1.12f } },
    { 2.20f, { 0.06f, 0.16f, 1.59f }, -0.45f, 0.50f, IN_LEFT, { -0.56f, -0.10f, 1.50f } },
    { 2.45f, { 0.07f, 0.04f, 1.58f }, -0.12f, 0.30f, IN_LEFT, { -0.28f, -0.44f, 1.12f } },
    { 2.72f, { 0.10f, 0.00f, SEAT_Z + 0.035f }, 0, 0.12f, IN_LEFT, { 0.09f, -0.36f, 0.74f } },
    { RIDE_UP_S, { 0.108f, 0, SEAT_Z }, 0, 0.03f, IN_LEFT, IN_RIGHT },
};
#define WAY_UP_KEYS SHAPE_COUNT(WAY_UP)
/* her hands on the way, in the mirror too: the left one on the mane before the saddle all the time,
 * the right one on the saddle's back arch until she stands in the stirrup, then on the front one; at
 * last both take the reins (REINS: the left hand) */
static const Vec3 ON_MANE = { 0.31f, 0.045f, 1.405f }, ON_CANTLE = { -0.115f, 0.07f, 1.455f },
                  ON_POMMEL = { 0.25f, -0.05f, 1.475f }, REINS = { 0.37f, 0.07f, 1.53f };

/* by pace, from standing on: how she sits */
static const float LEANS[1 + HORSE_PACES] = { 0.0f, 0.03f, 0.17f, 0.12f, 0.46f };

typedef struct { /* what the parts of a posture are made from */
    Vec3 pelvis, sole[SIDE_COUNT];
    BodyAxes hips, chest, head;
} Seat;

static Vec3 on_horse(const HorsePose *pose, Vec3 at_m) {
    return horse_on_trunk(pose, vec3_scale(at_m, 1 / HORSE_WITHERS_M));
}

/* ---- to it ---- */

Vec2 ride_beside(const Ride *ride, const Horse *horse) {
    const Vec2 beside = { BESIDE_AHEAD_M, ride_side(ride) * BESIDE_LEFT_M };
    return vec2_add(horse_at(horse), vec2_rot(beside, horse->walker.heading_rad));
}

float ride_faces_rad(const Ride *ride, const Horse *horse) {
    return horse->walker.heading_rad + ride_side(ride) * BESIDE_FACES_RAD;
}

bool ride_begin(Ride *ride, Horse *horse, const Entity *her) {
    const Vec2 off = vec2_sub((Vec2){ her->pos.x, her->pos.y }, horse_at(horse));
    if (!horse->is_there || ride->state != RIDE_NOT || horse->trust < HORSE_TRUSTS ||
        horse->mood == HORSE_SHIES || vec2_len(off) > MOUNTS_WITHIN_M) {
        return false;
    }
    ride->state = RIDE_GOES;
    ride->goes_s = ride->stays_s = 0;
    horse_change_to(horse, HORSE_WAITS);
    return true;
}

/* ---- her keys ---- */

Input ride_steer(Ride *ride, Horse *horse, const Input *in, float dt_s) {
    Input left = input_neutral();
    left.aim = in->aim;
    left.pressed[ACT_ATTACK] = in->pressed[ACT_ATTACK] && ride->state == RIDE_SITS;
    left.held[ACT_ATTACK] = in->held[ACT_ATTACK] && ride->state == RIDE_SITS;
    left.pressed[ACT_SHEATHE] = in->pressed[ACT_SHEATHE];
    left.held[ACT_CALL_RAIN] = in->held[ACT_CALL_RAIN] && ride->state == RIDE_SITS;
    HorseRein *rein = &horse->rein;
    if (ride->state != RIDE_SITS) {
        rein->pace = 0;
        return left;
    }
    ride->gets_down = ride->gets_down || in->pressed[ACT_INTERACT];
    if (ride->gets_down) {
        rein->pace = 0;
        return left;
    }
    /* not while the keys point back: then it slows down or turns about */
    if (in->pressed[ACT_RUN] && rein->pace < HORSE_PACES && ride->back_s == 0) {
        rein->pace++;
    }
    if (ride->aims) {
        left.move = in->move;
    }
    if (ride->aims || vec2_len(in->move) < KEY_LEAST) { /* it goes on as it goes */
        ride->back_s = 0;
        rein->way_rad = horse->walker.heading_rad;
        return left;
    }
    const float way_rad = atan2f(in->move.y, in->move.x);
    const float off = remainderf(way_rad - horse->walker.heading_rad, TAU_F);
    const bool turns_about = rein->pace <= 1 && ride->back_s > SLOWS_EVERY_S &&
                             horse->walker.speed_mps < HORSE_SPEEDS[HORSE_WALK].usual_mps;
    if (fabsf(off) < BACK_RAD || turns_about) {
        ride->back_s = turns_about && fabsf(off) >= BACK_RAD ? ride->back_s : 0;
        rein->way_rad = way_rad;
        rein->pace = rein->pace > 0 ? rein->pace : 1;
        return left;
    }
    const float before_s = ride->back_s;
    ride->back_s += dt_s;
    const bool asks_again = floorf(before_s / SLOWS_EVERY_S) < floorf(ride->back_s / SLOWS_EVERY_S);
    if ((before_s == 0 || asks_again) && rein->pace > 0) {
        rein->pace--;
        ride->back_s = rein->pace == 0 ? dt_s : ride->back_s;
    }
    rein->way_rad = horse->walker.heading_rad;
    return left;
}

/* ---- the time ---- */

bool ride_step(Ride *ride, Horse *horse, const Skeleton *body, float dt_s) {
    if (ride->state == RIDE_MOUNTS) {
        if (ride->climbs_s == 0) {
            ride->stood = *body;
        }
        ride->climbs_s += dt_s;
        if (ride->climbs_s >= RIDE_UP_S) {
            ride->climbs_s = RIDE_UP_S;
            ride->state = RIDE_SITS;
            horse_change_to(horse, HORSE_RIDDEN);
            horse->rein = (HorseRein){ 0, horse->walker.heading_rad };
        }
    } else if (ride->state == RIDE_DISMOUNTS) {
        ride->climbs_s -= DOWN_SPEED * dt_s;
        if (ride->climbs_s <= 0) {
            horse_change_to(horse, HORSE_WAITS);
            *ride = (Ride){ .whistles = ride->whistles };
            return false;
        }
    } else if (ride->state == RIDE_SITS && ride->gets_down && horse->walker.speed_mps < STANDS_MPS) {
        ride->state = RIDE_DISMOUNTS;
        ride->gets_down = false;
    }
    /* its whole weight hangs in one stirrup */
    horse->gait.laden_rad =
        ride_carries(ride)
            ? ride_side(ride) * LADEN_RAD * shape_smooth(1.2f, 1.7f, ride->climbs_s) *
                  shape_smooth(2.7f, 2.2f, ride->climbs_s)
            : 0;
    return true;
}

float ride_holds(const Ride *ride) {
    return ride_carries(ride) ? shape_smooth(0.10f, 0.45f, ride->climbs_s) : 0;
}

/* ---- the way up ---- */

/* through the keys without a stop at any: each slope is that between its neighbours */
static float curve(float a, float b, float c, float d, const float t[4], float at_s) {
    const float long_s = t[2] - t[1], s = clampf((at_s - t[1]) / long_s, 0, 1);
    const float from = t[2] > t[0] ? (c - a) / (t[2] - t[0]) * long_s : 0;
    const float to = t[3] > t[1] ? (d - b) / (t[3] - t[1]) * long_s : 0;
    const float s2 = s * s, s3 = s2 * s;
    return b * (2 * s3 - 3 * s2 + 1) + from * (s3 - 2 * s2 + s) + c * (3 * s2 - 2 * s3) + to * (s3 - s2);
}

static MountKey way_up_at(float at_s) {
    int32_t i = 0;
    while (i < WAY_UP_KEYS - 2 && WAY_UP[i + 1].at_s < at_s) {
        i++;
    }
    const MountKey *k[4] = { &WAY_UP[i > 0 ? i - 1 : 0], &WAY_UP[i], &WAY_UP[i + 1],
                             &WAY_UP[i + 2 < WAY_UP_KEYS ? i + 2 : i + 1] };
    const float t[4] = { k[0]->at_s, k[1]->at_s, k[2]->at_s, k[3]->at_s };
    MountKey out;
    /* a key is nothing but floats */
    for (size_t n = 0; n < sizeof out / sizeof(float); n++) {
        ((float *)&out)[n] = curve(((const float *)k[0])[n], ((const float *)k[1])[n],
                                   ((const float *)k[2])[n], ((const float *)k[3])[n], t, at_s);
    }
    return out;
}

static Vec3 mirrored(Vec3 on_left, float side) {
    return (Vec3){ on_left.x, side * on_left.y, on_left.z };
}

static Seat seat_on_the_way(const Ride *ride, const Horse *horse) {
    const HorsePose *pose = &horse->gait.pose;
    const MountKey key = way_up_at(ride->climbs_s);
    const float mounts_on = ride_side(ride);
    const float heading = horse->walker.heading_rad + mounts_on * key.yaw_rad;
    const Vec3 lean = { cosf(heading) * key.lean, sinf(heading) * key.lean, 1 };
    const Vec3 half = { 0.4f * lean.x, 0.4f * lean.y, 1 };
    Seat seat = { .pelvis = on_horse(pose, mirrored(key.pelvis, mounts_on)),
                  .hips = body_axes(half, heading, 0),
                  .chest = body_axes(lean, heading, 0),
                  .head = body_axes(half, heading, 0) };
    const Vec3 soles[SIDE_COUNT] = { ride->from_right ? key.right_sole : key.left_sole,
                                     ride->from_right ? key.left_sole : key.right_sole };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        seat.sole[side] = on_horse(pose, mirrored(soles[side], mounts_on));
        seat.sole[side].z = fmaxf(seat.sole[side].z, horse->body.pos.z);
    }
    return seat;
}

/* ---- in the saddle ---- */

static float lean_of(const Horse *horse, int32_t pace) {
    const HorseJump *jump = &horse->jump;
    if (jump->refuses) {
        return REFUSED_LEAN;
    }
    switch (jump->does) {
    case HORSE_JUMP_NOT: break;
    case HORSE_JUMP_GATHERS: return GATHERS_LEAN;
    case HORSE_JUMP_FLIES:
        return lerpf(CLIMBS_LEAN, COMES_DOWN_LEAN, smoothf(0.35f, 0.85f, horse_jump_share(jump)));
    case HORSE_JUMP_LANDS: return LANDS_LEAN;
    }
    return LEANS[pace];
}

/* the way of the arrow against that of the horse, on the side over which she turns to it */
static float shoots_aside_rad(const Ride *ride, float heading) {
    const float off = remainderf(ride->shoots_rad - heading, TAU_F);
    return off < BEHIND_RIGHT_RAD ? off + TAU_F : off;
}

static Seat seat_in_the_saddle(Ride *ride, const Horse *horse, const HeroStance *stance, float dt_s) {
    const HorseGait *gait = &horse->gait;
    const HorsePose *pose = &gait->pose;
    const float goes = horse->walker.speed_mps, heading = horse->walker.heading_rad;
    const int32_t pace = goes < STANDS_MPS ? 0 : 1 + (int32_t)horse->pace;
    const bool jumps = horse->jump.does != HORSE_JUMP_NOT || horse->jump.refuses;
    const bool flies = horse->jump.does == HORSE_JUMP_FLIES;
    spring_step(&ride->lean.at, &ride->lean.rate, lean_of(horse, pace), jumps ? 13 : 5, dt_s);
    const bool trots = pace == 1 + HORSE_TROT, gallops = pace == 1 + HORSE_GALLOP;
    /* up with one pair of legs, down with the other */
    const float posts = trots ? POSTS_M * (0.5f + 0.5f * cosf(TAU_F * (gait->phase - 0.22f))) : 0;
    spring_step(&ride->rises_m.at, &ride->rises_m.rate, flies ? JUMP_RISES_M : gallops ? GALLOP_RISES_M : posts,
                trots ? 24 : 8, dt_s);
    spring_step(&ride->back_m.at, &ride->back_m.rate, gallops ? 0.06f : 0, 5, dt_s);
    /* a cut goes down beside the horse, not over its neck */
    const float aims_aside = shoots_aside_rad(ride, heading);
    const float turns_to = clampf(aims_aside + BREAST_OFF_ARROW_RAD, TURNS_RIGHT_RAD, TURNS_LEFT_RAD);
    spring_step(&ride->aside_rad.at, &ride->aside_rad.rate,
                ride->cuts ? CUTS_ASIDE_RAD : ride->shoots * turns_to, 11, dt_s);
    const float swings = horse_stretched(gait);
    const float turned = heading + ride->aside_rad.at + stance->chest_rad;
    const float pitch = asinf(clampf(pose->trunk.fwd.z, -1, 1));
    const float roll = asinf(clampf(pose->trunk.left.z, -1, 1));
    /* her hips go with its back, her shoulders stay */
    const float hips_lean = 0.45f * ride->lean.at - 0.85f * pitch;
    const float chest_lean = ride->lean.at - 0.15f * pitch + stance->lean * 0.5f + SWINGS_RAD * swings;
    const Vec3 fwd = { cosf(heading), sinf(heading), 0 }, left = { -fwd.y, fwd.x, 0 };
    const float sideways = -tanf(roll);
#define UP(lean, share)                                                      \
    ((Vec3){ fwd.x *(lean) + left.x * sideways * (share),                    \
             fwd.y *(lean) + left.y * sideways * (share), 1 })
    const float rides_to = clampf(remainderf(horse->rein.way_rad - heading, TAU_F), -0.8f, 0.8f);
    const float looks = heading + lerpf(rides_to, aims_aside, ride->shoots);
    Seat seat = { .pelvis = on_horse(pose, (Vec3){ 0.108f - ride->back_m.at - SWINGS_M * swings, 0,
                                                   SEAT_Z + ride->rises_m.at + 0.4f * SWINGS_M * swings }),
                  .hips = body_axes(UP(hips_lean, 1), lerpf(heading, turned, lerpf(0.4f, 0.25f, ride->shoots)), 0),
                  .chest = body_axes(UP(chest_lean, 0.6f), turned, 0),
                  .head = body_axes(UP(0.25f * chest_lean, 0.2f), looks, 0) };
#undef UP
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        seat.sole[side] = horse_stirrup(pose, side == SIDE_LEFT);
    }
    return seat;
}

/* ---- her joints ---- */

static void put_trunk(const Seat *seat, Skeleton *body) {
    const BodyBuild *build = &HER_BUILD;
    Vec3 *joint = body->joint;
    body->pelvis = seat->hips;
    body->chest = seat->chest;
    body->head = seat->head;
    const Vec3 loin = vec3_norm(vec3_add(body->pelvis.up, body->chest.up));
    joint[JOINT_PELVIS] = seat->pelvis;
    joint[JOINT_WAIST] = vec3_add(joint[JOINT_PELVIS], vec3_scale(loin, build->to_waist_m));
    joint[JOINT_NECK] = vec3_add(joint[JOINT_WAIST], vec3_scale(body->chest.up, build->to_neck_m));
    joint[JOINT_HEAD] = vec3_add(joint[JOINT_NECK], vec3_scale(body->head.up, build->to_head_m));
}

/* the feet point where the hips do; the knees too, and outwards round the horse */
static void put_leg(const Seat *seat, Skeleton *body, int32_t side, float astride) {
    const float out = side_sign(side);
    Vec3 *joint = body->joint;
    const Vec3 hip = vec3_add(seat->pelvis, vec3_scale(seat->hips.left, out * HALF_HIPS_M));
    const Vec3 toes = vec3_norm((Vec3){ seat->hips.fwd.x, seat->hips.fwd.y, 0 });
    Vec3 ankle = seat->sole[side];
    ankle.z += ANKLE_HEIGHT_M;
    const Vec3 leg = vec3_sub(ankle, hip);
    const float most_m = 0.995f * (THIGH_M + SHANK_M), long_m = vec3_len(leg);
    ankle = long_m > most_m ? vec3_add(hip, vec3_scale(leg, most_m / long_m)) : ankle;
    const Vec3 pole = vec3_add(toes, vec3_scale(seat->hips.left, 0.55f * out * astride));
    joint[joint_of(JOINT_HIP, side)] = hip;
    joint[joint_of(JOINT_KNEE, side)] =
        limb_middle_joint(hip, ankle, (LimbLengths){ THIGH_M, SHANK_M }, pole);
    joint[joint_of(JOINT_ANKLE, side)] = ankle;
    const Vec3 under = { ankle.x, ankle.y, ankle.z - ANKLE_HEIGHT_M };
    joint[joint_of(JOINT_BALL, side)] = vec3_add(under, vec3_scale(toes, BALL_AHEAD_M));
    joint[joint_of(JOINT_TOE, side)] = vec3_add(under, vec3_scale(toes, TOE_AHEAD_M));
}

/* hanging, a little bent: from there a hand reaches for something, or lies on her thigh */
static void put_arm(Skeleton *body, int32_t side) {
    const float out = side_sign(side);
    const BodyAxes *chest = &body->chest;
    const Vec3 shoulder =
        vec3_add(body->joint[JOINT_NECK],
                 body_axes_vector(chest, (Vec3){ 0, out * HALF_SHOULDERS_M,
                                                 HER_BUILD.shoulder_over_neck_m }));
    const Vec3 hip = body->joint[joint_of(JOINT_HIP, side)],
               knee = body->joint[joint_of(JOINT_KNEE, side)];
    Vec3 rests = vec3_add(vec3_lerp(hip, knee, 0.42f), vec3_scale(chest->left, 0.05f * out));
    rests.z += 0.11f;
    const Vec3 pole = body_axes_vector(chest, (Vec3){ -0.8f, 0.5f * out, -0.2f });
    const Vec3 elbow =
        limb_middle_joint(shoulder, rests, (LimbLengths){ UPPER_ARM_M, FOREARM_M }, pole);
    const Vec3 along = vec3_norm(vec3_sub(knee, hip));
    const Vec3 wrist = vec3_add(elbow, vec3_scale(vec3_norm(vec3_sub(rests, elbow)), FOREARM_M));
    body->joint[joint_of(JOINT_SHOULDER, side)] = shoulder;
    body->joint[joint_of(JOINT_ELBOW, side)] = elbow;
    body->joint[joint_of(JOINT_WRIST, side)] = wrist;
    body->joint[joint_of(JOINT_HAND, side)] = vec3_add(wrist, vec3_scale(along, HAND_M));
    body->hand[side] = (HandShape){ vec3_scale(chest->up, -1), 0.35f, 1, 0 };
}

/* a fist round something: the middle of the palm is on it */
static void hold(Skeleton *body, int32_t side, Vec3 at, Vec3 fingers, Vec3 palm, float share, float shuts) {
    const ArmGoal goal = { .wrist = vec3_sub(at, vec3_scale(fingers, PALM_M)),
                           .fingers = fingers,
                           .pole = body_axes_vector(&body->chest, (Vec3){ -0.5f, 0.5f * side_sign(side), -0.8f }),
                           .share = share,
                           .palm = palm,
                           .cups = shape_smooth(0.85f, 1, share),
                           .shuts = shuts };
    skeleton_reach(body, side, &goal);
}

void ride_pose(Ride *ride, const Horse *horse, const HeroStance *stance, HeroGait *gait,
               float dt_s) {
    if (!ride_carries(ride)) {
        return;
    }
    const HorsePose *pose = &horse->gait.pose;
    const BodyAxes *trunk = &pose->trunk;
    Skeleton *body = &gait->body;
    const float t = ride->climbs_s, sits = shape_smooth(2.55f, RIDE_UP_S, t);
    const Seat seat = ride->state == RIDE_SITS ? seat_in_the_saddle(ride, horse, stance, dt_s)
                                               : seat_on_the_way(ride, horse);
    const Skeleton stands = ride->state == RIDE_MOUNTS ? ride->stood : *body;
    put_trunk(&seat, body);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        put_leg(&seat, body, side, shape_smooth(1.9f, 2.7f, t));
        put_arm(body, side);
    }
    if (t < LAYS_ON_HER_S) { /* from how she stands; her feet stay where they are */
        skeleton_come_from(body, &stands, shape_smooth(0, LAYS_ON_HER_S, t));
    }
    const float mounts_on = ride_side(ride);
    const int32_t near = ride->from_right ? SIDE_RIGHT : SIDE_LEFT, far = 1 - near;
    const Vec3 down = vec3_scale(trunk->up, -1);
    const Vec3 to_near = vec3_scale(trunk->left, mounts_on), to_far = vec3_scale(to_near, -1);
    const Vec3 ahead = vec3_norm(vec3_add(trunk->fwd, vec3_scale(down, 0.35f)));
    /* the one nearer to its head: the mane, and in the saddle the reins */
    const Vec3 mane = on_horse(pose, mirrored(ON_MANE, mounts_on));
    /* her hands go with the head of the horse, so that the reins stay as tight as they are */
    const float over = horse->jump.does == HORSE_JUMP_FLIES ? sinf(PI_F * horse_jump_share(&horse->jump)) : 0;
    const float gives_m = GIVES_M * horse_stretched(&horse->gait) + JUMP_GIVES_M * over;
    const Vec3 gives = { gives_m, 0, -0.3f * gives_m };
    const Vec3 reins = on_horse(pose, vec3_add(mirrored(REINS, mounts_on), gives));
    const Vec3 across = vec3_norm(vec3_add(to_far, vec3_scale(down, 0.6f)));
    hold(body, near, vec3_lerp(mane, reins, sits), vec3_norm(vec3_lerp(across, ahead, sits)),
         vec3_lerp(down, to_far, sits), shape_smooth(0.05f, 0.45f, t), sits);
    /* the other: from the back of the saddle to its front, and from there to the reins */
    const float changes = shape_smooth(1.75f, 2.10f, t);
    const Vec3 arch = mirrored(vec3_lerp(ON_CANTLE, ON_POMMEL, changes), mounts_on);
    const Vec3 at = vec3_add(on_horse(pose, arch),
                             vec3_scale(trunk->up, 0.10f * sinf(PI_F * changes)));
    const Vec3 beside = on_horse(pose, vec3_add(mirrored(REINS, -mounts_on), gives));
    hold(body, far, vec3_lerp(at, beside, sits), vec3_norm(vec3_lerp(across, ahead, changes)),
         vec3_lerp(down, to_near, sits), shape_smooth(0.15f, 0.55f, t), sits);
    if (ride->state == RIDE_DISMOUNTS && t < LANDS_S) { /* her gait has her feet again */
        return;
    }
    for (int32_t side = 0; side < SIDE_COUNT; side++) { /* no step of hers is heard or seen */
        gait->foot[side].planted = false;
        gait->foot[side].ankle = body->joint[joint_of(JOINT_ANKLE, side)];
    }
}

uint32_t ride_hash(uint32_t hash, const Ride *ride) {
    if (ride->state == RIDE_NOT) {
        return hash;
    }
    const float parts[] = { (float)ride->state, ride->climbs_s,  ride->back_s,
                            ride->lean.at,      ride->rises_m.at, ride->back_m.at,
                            ride->aside_rad.at,   ride_side(ride) };
    return fnv1a_bytes(hash, parts, sizeof parts);
}
