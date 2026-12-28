#include "horse_pose.h"

#include "clock.h"
#include "hash.h"
#include "physics_constants.h"
#include "spring.h"

/* parts of the height of the withers, as in horse_pose.h */
#define LOIN_AHEAD (-0.10f) /* there the croup turns against the back */
#define LOIN_UP 0.88f
#define THIGH 0.247f
#define SHANK 0.272f
#define HIND_CANNON 0.245f
#define THIGH_AHEAD_RAD 0.56f /* the thigh slopes forward so much more than the cannon */
#define FOREARM 0.262f
#define FORE_CANNON 0.190f
#define PASTERN 0.125f
#define PASTERN_RAD 0.72f /* off the upright, standing */
#define SINKS_RAD 1.0f /* it lies down no flatter under load, */
#define FOLDS_RAD 0.8f /* and is folded back no farther in the air */
#define HEAD 0.365f
#define EAR 0.150f
#define DOCK 0.10f /* the bone in the tail */
#define TAIL_NODE 0.155f
#define LOCK 0.23f
#define LEFT_LOCK 0.62f /* of the others: so short are those that fall to its left */
#define LEANS_ON_RAD 0.15f /* galloping its neck goes so far down, and up again, */
#define NOSE_OUT_RAD 0.12f /* its nose out, */
#define NECK_STRETCHES 0.07f /* and the neck so much longer, */
#define STRETCHED_AT 0.46f /* when in the stride the fore legs carry */
#define NECK_HALF 0.062f /* its breadth: a lock lies on it, not in it */

#define SHOULDER_SWINGS 0.42f /* the part of the way of a fore hoof that its elbow goes too */
#define HIP_SWINGS 0.12f
#define TUCKS 0.55f /* rad for a withers' height that both hind hooves are ahead */
#define SINKS 0.045f /* galloping it lies lower */
#define WALK_NOD_RAD 0.075f
#define NECK_PER_S 5.0f
#define EAR_PER_S 13.0f
#define SHIFT_PER_S 1.6f
#define SHIFT_ASIDE 0.020f
#define TAIL_APART 0.014f /* its chains, at the end of the bone */
#define HAIR_DRAG_PER_M 0.16f
#define TORN_AIR 0.16f /* of its speed: so much the air behind its haunches goes to and fro */
#define TORN_HZ 1.7f /* by eye, as the two above */
#define LIFTS 0.030f /* so high over the crest an end goes: the locks lie on each other */
#define WELLS_UP 0.35f /* of its speed */
#define LOCK_SALT 0x10c4u
#define MANE_WAVES 2 /* for one of the tail */
#define MANE_DRAG_PER_M 0.30f
#define MANE_SPRING_PER_S2 34.0f
#define HAIR_DAMPS_PER_S 6.0f
#define HAIR_BENDS_PER_S2 26.0f /* a thick tail does not fold: so hard it goes on as the part before it */

#define HOOF_COMES_OVER_S 0.05f /* from the way of one posture to that of the next */

/* a jump by hand: where its hooves are against its trunk, parts of its height as in horse_on_trunk */
typedef struct {
    float share; /* of the flight */
    Vec2 fore, hind; /* ahead, up */
} LeapKey;
static const LeapKey LEAP[] = {
    { 0.00f, { 0.44f, 0.24f }, { -0.60f, 0.02f } }, /* the hind legs have pushed and are straight */
    { 0.30f, { 0.42f, 0.33f }, { -0.72f, 0.20f } }, /* fore legs folded under its chest */
    { 0.62f, { 0.50f, 0.27f }, { -0.66f, 0.36f } }, /* now the hind ones fold */
    { 1.00f, { 0.56f, 0.10f }, { -0.30f, 0.26f } }, /* the fore ones reach for the ground */
};

static void put_trunk(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going);
static void put_hooves(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going);
static void put_head(HorseGait *gait, const HorseBearing *bearing, const HorseGoing *going);
static void put_leg(HorseGait *gait, const HorseGoing *going, int32_t i);
static void put_tail(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going);
static void put_mane(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going);

void horse_pose_put(HorseGait *gait, const HorseMotion *motion, const HorseBearing *bearing,
                    const HorseGoing *going) {
    spring_step(&gait->shift.at, &gait->shift.rate, bearing->shifts, SHIFT_PER_S, going->dt_s);
    spring_step(&gait->tail.at, &gait->tail.rate, bearing->tail_rad, 9, going->dt_s);
    put_trunk(gait, motion, going);
    put_head(gait, bearing, going);
    put_hooves(gait, motion, going);
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        put_leg(gait, going, i);
    }
    put_tail(gait, motion, going);
    put_mane(gait, motion, going);
}

Vec3 horse_on_trunk(const HorsePose *pose, Vec3 at) {
    /* its seat is one place of the trunk, so all others follow from it */
    const Vec3 off = { at.x - 0.08f, at.y, at.z - 1.0f };
    return vec3_add(pose->at[HORSE_SEAT],
                    vec3_scale(body_axes_vector(&pose->trunk, off), HORSE_WITHERS_M));
}

Vec3 horse_stirrup(const HorsePose *pose, bool is_left) {
    const float aside = is_left ? HORSE_STIRRUP_ASIDE : -HORSE_STIRRUP_ASIDE;
    return horse_on_trunk(pose, (Vec3){ HORSE_STIRRUP_AHEAD, aside, HORSE_STIRRUP_UP });
}

/* how far ahead of its usual place the hind pair is, in withers: gathered under it above 0 */
static float gathers(const HorseGait *gait, const HorseMotion *motion, const HorseGoing *going) {
    float sum_m = 0;
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        if (!hoof_is_fore(i)) {
            sum_m += vec3_dot(vec3_sub(gait->hoof[i].at, motion->pos), going->fwd);
        }
    }
    return 0.5f * sum_m / HORSE_WITHERS_M - HIP_AHEAD;
}

static void put_trunk(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going) {
    const float h = HORSE_WITHERS_M;
    const float slope = (gait->withers_m.at - gait->croup_m.at) / (0.66f * h);
    const float pitch = atanf(slope) + gait->pitch_rad.at + gait->leap_rad.at;
    const Vec3 up = { -going->fwd.x * sinf(pitch), -going->fwd.y * sinf(pitch), cosf(pitch) };
    HorsePose *pose = &gait->pose;
    pose->trunk = body_axes(up, motion->heading_rad, gait->lean_rad.at);
    const BodyAxes level = body_axes((Vec3){ 0, 0, 1 }, motion->heading_rad, gait->lean_rad.at);
    const float rests = fmaxf(1 - 2 * going->speed_mps, 0) * gait->shift.at;
    const float mass_m = (MASS_UP - SINKS * gait->gallops) * h + gait->rise_m.at + gait->crouch_m.at;
    const float under_m = 0.5f * (gait->croup_m.at + gait->withers_m.at);
    const Vec3 ground = { motion->pos.x, motion->pos.y, horse_flies(motion) ? motion->pos.z : under_m };
    const Vec3 mass = vec3_add(ground, vec3_add(vec3_scale(level.up, mass_m),
                                                vec3_scale(going->left, SHIFT_ASIDE * h * rests)));
    const Vec3 seat = { 0.08f - MASS_AHEAD, 0, 1.0f - MASS_UP };
    pose->at[HORSE_SEAT] = vec3_add(mass, vec3_scale(body_axes_vector(&pose->trunk, seat), h));

    /* with the hind legs under it its back bends up and the croup goes down */
    const float tuck = TUCKS * gait->gallops * gathers(gait, motion, going);
    const float c = cosf(tuck), s = sinf(tuck);
#define ON_CROUP(a, b, z)                                                                  \
    horse_on_trunk(pose, (Vec3){ LOIN_AHEAD + ((a) - LOIN_AHEAD) * c - ((z) - LOIN_UP) * s, b, \
                                 LOIN_UP + ((z) - LOIN_UP) * c + ((a) - LOIN_AHEAD) * s })
    pose->at[HORSE_DOCK] = ON_CROUP(-0.490f, 0, 0.880f);
    pose->at[HORSE_CROUP] = ON_CROUP(-0.34f, 0, 0.785f);
    pose->at[HORSE_BELLY] = horse_on_trunk(pose, (Vec3){ -0.06f, 0, 0.748f + 0.10f * tuck });
    pose->at[HORSE_GIRTH] = horse_on_trunk(pose, (Vec3){ 0.21f, 0, 0.742f });
    pose->at[HORSE_CHEST] = horse_on_trunk(pose, (Vec3){ 0.455f, 0, 0.700f });
    pose->at[HORSE_NECK] = horse_on_trunk(pose, (Vec3){ 0.405f, 0, 0.850f });
    /* walking and trotting its croup rises over the hind leg that carries */
    const float over_left = cosf(TAU_F * (gait->phase - 0.5f * gait->duty[0]));
    const float sways = 0.022f * fminf(going->speed_mps, 1) * (1 - gait->gallops) * over_left;
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        const float side = hoof_side(i);
        pose->at[horse_leg_joint(i, LEG_ROOT)] =
            hoof_is_fore(i)
                ? horse_on_trunk(pose, (Vec3){ ELBOW_AHEAD, side * FORE_APART, ELBOW_UP })
                : ON_CROUP(HIP_AHEAD, side * HIND_APART, HIP_UP + side * sways);
    }
#undef ON_CROUP
}

/* in the air, where its folded legs are; and after each change softly from where they were */
static void put_hooves(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going) {
    const HorseJumpDoes does = motion->jump ? motion->jump->does : HORSE_JUMP_NOT;
    const bool flies = does == HORSE_JUMP_FLIES;
    const float share = flies ? horse_jump_share(motion->jump) : 0;
    int32_t k = 0;
    while (k < 2 && LEAP[k + 1].share < share) {
        k++;
    }
    const float part = smoothf(LEAP[k].share, LEAP[k + 1].share, share);
    const bool changes = flies != (gait->jumps == HORSE_JUMP_FLIES);
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        HorseHoof *hoof = &gait->hoof[i];
        const Vec3 was = gait->prev.at[horse_leg_joint(i, LEG_HOOF)];
        if (flies) {
            const bool fore = hoof_is_fore(i);
            const Vec2 at = fore ? vec2_lerp(LEAP[k].fore, LEAP[k + 1].fore, part)
                                 : vec2_lerp(LEAP[k].hind, LEAP[k + 1].hind, part);
            const float aside = hoof_side(i) * (fore ? FORE_APART : HIND_APART);
            hoof->at = horse_on_trunk(&gait->pose, (Vec3){ at.x, aside, at.y });
            /* for the pastern and the knee: folded, and straight to land */
            hoof->swing = fore ? lerpf(0.25f, 0.99f, smoothf(0.6f, 1, share)) : 0.30f;
        }
        const bool stands = hoof->planted;
        if (changes && !stands) {
            const Vec3 carried = vec3_add(was, vec3_scale(motion->vel, going->dt_s));
            gait->hoof_off[i] = vec3_sub(carried, hoof->at);
        }
        const float left = expf(-going->dt_s / HOOF_COMES_OVER_S);
        gait->hoof_off[i] = stands ? (Vec3){ 0, 0, 0 } : vec3_scale(gait->hoof_off[i], left);
    }
    gait->jumps = does;
}

static Vec3 pointing(const HorseGoing *going, float aside_rad, float up_rad) {
    const Vec3 level =
        vec3_add(vec3_scale(going->fwd, cosf(aside_rad)), vec3_scale(going->left, sinf(aside_rad)));
    Vec3 out = vec3_scale(level, cosf(up_rad));
    out.z = sinf(up_rad);
    return out;
}

float horse_stretched(const HorseGait *gait) {
    return gait->gallops * cosf(TAU_F * (gait->phase - STRETCHED_AT));
}

static void put_head(HorseGait *gait, const HorseBearing *bearing, const HorseGoing *going) {
    const float h = HORSE_WITHERS_M, dt_s = going->dt_s, per_s = NECK_PER_S * bearing->quick;
    Vec3 *to = gait->pose.at;
    float neck_rad = bearing->neck_rad, nose_rad = bearing->nose_rad;
    if (bearing->grazes) { /* as far down as its lips need to touch what is there */
        nose_rad = -1.25f + bearing->nose_rad;
        const Vec3 over = vec3_add(to[HORSE_NECK], vec3_scale(going->fwd, 0.30f * h));
        const float ground_m = horse_ground_m(going->around, (Vec2){ over.x, over.y }, over.z - h);
        const float down_m = to[HORSE_NECK].z - fmaxf(ground_m, bearing->lips_least_m);
        const float by_neck = down_m / h - HEAD * sinf(-nose_rad) - 0.035f;
        neck_rad = -asinf(clampf(by_neck, 0, 0.97f * NECK_LONG) / NECK_LONG);
    }
    spring_step(&gait->neck.at, &gait->neck.rate, neck_rad, per_s, dt_s);
    spring_step(&gait->nose.at, &gait->nose.rate, nose_rad, 1.2f * per_s, dt_s);
    spring_step(&gait->look.at, &gait->look.rate, bearing->look_rad, per_s, dt_s);
    /* walking its head goes down as each fore hoof comes down, cantering its withers shake it, and
     * trotting it is still */
    const float walks = fminf(going->speed_mps, 1) * (gait->duty[1] > 0.5f);
    const float nods =
        gait->gallops * gait->nod_rad.at - WALK_NOD_RAD * walks * cosf(2 * TAU_F * (gait->phase - 0.30f));
    /* galloping it leans out over the fore legs that carry, and comes back as the hind ones gather */
    const float leans = horse_stretched(gait);
    const float neck = gait->neck.at + nods - LEANS_ON_RAD * leans, look = gait->look.at;
    const float nose_at = gait->nose.at + 0.5f * nods + NOSE_OUT_RAD * leans;
    const float half_m = 0.5f * NECK_LONG * (1 + NECK_STRETCHES * leans) * h;
    /* its neck is bent: steep where it leaves the trunk when it is down, flatter towards the poll */
    const float curl = gait->neck.at > 0 ? 0.16f : -0.10f;
    const Vec3 lower = pointing(going, 0.30f * look, neck + curl);
    const Vec3 upper = pointing(going, 0.70f * look, neck - curl);
    const Vec3 nose = pointing(going, look, nose_at);
    to[HORSE_THROAT] = vec3_add(to[HORSE_NECK], vec3_scale(lower, half_m));
    to[HORSE_POLL] = vec3_add(to[HORSE_THROAT], vec3_scale(upper, half_m));
    to[HORSE_NOSE] = vec3_add(to[HORSE_POLL], vec3_scale(nose, HEAD * h));
    const Vec3 brow = pointing(going, look, nose_at + PI_F / 2);
    const Vec3 side = vec3_cross(brow, nose);
    gait->pose.brow = brow;
    for (int32_t i = 0; i < 2; i++) {
        spring_step(&gait->ear[i].at, &gait->ear[i].rate, bearing->ear[i], EAR_PER_S, dt_s);
        const float out = i == 0 ? 1.0f : -1.0f, turned = gait->ear[i].at;
        const Vec3 back = vec3_scale(nose, -0.62f + 0.42f * turned);
        const Vec3 tip = vec3_norm(vec3_add(vec3_scale(side, out * (0.48f - 0.16f * turned)),
                                            vec3_add(vec3_scale(brow, 0.75f + 0.2f * turned), back)));
        to[HORSE_EAR_LEFT + i] = vec3_add(to[HORSE_POLL], vec3_scale(tip, EAR * h));
    }
}

/* The fore leg bends at the knee, which goes forward. In the hind leg stifle and hock can only bend
 * together: thigh and cannon keep their angle to each other, so the two are one bone of a triangle
 * whose other one is the shank. */
static void put_leg(HorseGait *gait, const HorseGoing *going, int32_t i) {
    const float h = HORSE_WITHERS_M;
    const bool fore = hoof_is_fore(i);
    const HorseHoof *hoof = &gait->hoof[i];
    Vec3 *to = &gait->pose.at[horse_leg_joint(i, LEG_ROOT)];
    Vec3 sole = vec3_add(hoof->at, gait->hoof_off[i]);
    sole.z = fmaxf(sole.z, terrain_height(going->around->terrain, sole.x, sole.y));
    const float over_m = fmaxf(to[LEG_ROOT].z - sole.z, 0.2f * h);
    const float ahead_m = vec3_dot(vec3_sub(sole, to[LEG_ROOT]), going->fwd);
    /* the pastern slopes back up from the hoof, under load the more; it tips over it as the leg goes
     * back, and in the air it is folded */
    float since = gait->phase - hoof->comes;
    since -= floorf(since);
    const float loaded = hoof->planted && gait->rate_hz > 0
                             ? sinf(PI_F * fminf(since / gait->duty[fore], 1)) / gait->duty[fore]
                             : 0;
    const float fold = hoof->planted ? 0 : sinf(PI_F * sqrtf(hoof->swing));
    const float tips = clampf(PASTERN_RAD + 0.07f * loaded - 1.1f * fmaxf(-ahead_m / over_m, 0) - (fore ? 1.5f : 1.2f) * fold,
                              -FOLDS_RAD, SINKS_RAD);
    Vec3 pastern = vec3_scale(going->fwd, -sinf(tips) * PASTERN * h);
    pastern.z = cosf(tips) * PASTERN * h;
    to[LEG_HOOF] = sole;
    to[LEG_FETLOCK] = vec3_add(sole, pastern);
    /* shoulder and pelvis swing along: the leg alone would not reach so far */
    const float along_m = clampf((fore ? SHOULDER_SWINGS : HIP_SWINGS) * ahead_m, -0.2f * h, 0.2f * h);
    to[LEG_ROOT] = vec3_add(to[LEG_ROOT], vec3_scale(going->fwd, along_m));
    const float both = sqrtf(THIGH * THIGH + HIND_CANNON * HIND_CANNON +
                             2 * THIGH * HIND_CANNON * cosf(THIGH_AHEAD_RAD));
    const LimbLengths bones = fore ? (LimbLengths){ FOREARM * h, FORE_CANNON * h }
                                   : (LimbLengths){ both * h, SHANK * h };
    const Vec3 leg = vec3_sub(to[LEG_FETLOCK], to[LEG_ROOT]);
    const float missing_m = fmaxf(vec3_len(leg) - 0.997f * (bones.upper_m + bones.lower_m), 0);
    to[LEG_ROOT] = vec3_add(to[LEG_ROOT], vec3_scale(vec3_norm(leg), missing_m));
    if (fore) { /* its knee is locked while it carries: the elbow is pushed up between ribs and shoulder */
        const float lets_go = smoothf(0.22f, 0.02f, hoof->swing), will_land = smoothf(0.80f, 0.97f, hoof->swing);
        const float carries = hoof->planted ? 1 : fmaxf(lets_go, will_land);
        const float short_m = fmaxf(0.997f * (bones.upper_m + bones.lower_m) - vec3_len(leg), 0);
        to[LEG_ROOT] = vec3_sub(to[LEG_ROOT], vec3_scale(vec3_norm(leg), carries * short_m));
    }
    const Vec3 corner = limb_middle_joint(to[LEG_ROOT], to[LEG_FETLOCK], bones, going->fwd);
    if (fore) {
        to[LEG_LOWER] = corner;
        to[LEG_UPPER] = vec3_lerp(to[LEG_ROOT], corner, 0.5f);
        return;
    }
    const float thigh_rad = asinf(HIND_CANNON * sinf(THIGH_AHEAD_RAD) / both);
    const Vec3 one = vec3_norm(vec3_sub(corner, to[LEG_ROOT]));
    const Vec3 back = vec3_cross(going->left, one); /* square to it in the plane of the leg */
    const Vec3 thigh =
        vec3_add(vec3_scale(one, cosf(thigh_rad)), vec3_scale(back, -sinf(thigh_rad)));
    to[LEG_UPPER] = vec3_add(to[LEG_ROOT], vec3_scale(thigh, THIGH * h));
    to[LEG_LOWER] = vec3_add(to[LEG_UPPER], vec3_sub(to[LEG_FETLOCK], corner));
}

/* The way of a hair's end in this step: its weight or spring, the air it is drawn through, and no
 * farther from where it is held than it is long. */
static void hang(HorseGait *gait, int32_t joint, Vec3 held, float long_m, Vec3 pull_mps2,
                 Vec3 carried_mps) {
    Vec3 *vel = &gait->hair_mps[joint - HORSE_TAIL], *at = &gait->pose.at[joint];
    const float dt_s = 1.0f / SIM_HZ;
    const Vec3 was = gait->prev.at[joint];
    /* hair rubs on hair: that slows it against the body that carries it, not against the ground */
    const Vec3 swings = vec3_sub(vec3_add(*vel, vec3_scale(pull_mps2, dt_s)), carried_mps);
    *vel = vec3_add(carried_mps, vec3_scale(swings, expf(-HAIR_DAMPS_PER_S * dt_s)));
    const Vec3 off = vec3_sub(vec3_add(was, vec3_scale(*vel, dt_s)), held);
    const float far_m = vec3_len(off);
    *at = far_m > 4 * long_m ? vec3_add(held, (Vec3){ 0, 0, -long_m }) /* it was put elsewhere */
                             : vec3_add(held, vec3_scale(off, long_m / fmaxf(far_m, 1e-4f)));
    *vel = far_m > 4 * long_m ? (Vec3){ 0, 0, 0 } : vec3_scale(vec3_sub(*at, was), SIM_HZ);
}

static Vec3 air_drag(const HorseMotion *motion, Vec3 vel, float per_m) {
    const Vec3 through = { motion->wind_mps.x - vel.x, motion->wind_mps.y - vel.y, -vel.z };
    return vec3_scale(through, per_m * vec3_len(through));
}

static void put_tail(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going) {
    const float h = HORSE_WITHERS_M;
    Vec3 *to = gait->pose.at;
    gait->torn_s = fmodf(gait->torn_s + going->dt_s, 1 / TORN_HZ);
    const float fast = clampf(going->speed_mps / 8, 0, 1);
    const Vec3 along = pointing(going, PI_F - gait->tail.at, lerpf(-0.75f, -0.15f, fast));
    const Vec3 bone = vec3_add(to[HORSE_DOCK], vec3_scale(along, DOCK * h));
    for (int32_t chain = 0; chain < HORSE_TAIL_CHAINS; chain++) {
        const float side = 1 - 2 * (float)chain / (HORSE_TAIL_CHAINS - 1); /* 1 left .. -1 right */
        to[horse_tail_joint(chain, 0)] = vec3_add(bone, vec3_scale(going->left, side * TAIL_APART * h));
        Vec3 before = along; /* the way of the part of the tail that each node hangs from */
        for (int32_t node = 1; node < HORSE_TAIL_NODES; node++) {
            const int32_t joint = horse_tail_joint(chain, node);
            /* a wave of torn air runs down it, for each chain another */
            const float wave = sinf(TAU_F * TORN_HZ * gait->torn_s - 1.1f * (float)node + 0.9f * side);
            const Vec3 vel = gait->hair_mps[joint - HORSE_TAIL];
            const Vec3 torn = vec3_scale(going->left, -TORN_AIR * going->speed_mps * wave);
            Vec3 pull = air_drag(motion, vec3_add(vel, torn), HAIR_DRAG_PER_M * (1 + 0.2f * side));
            pull.z -= GRAVITY_MPS2;
            const Vec3 straight = vec3_add(to[joint - 1], vec3_scale(before, TAIL_NODE * h));
            pull = vec3_add(pull, vec3_scale(vec3_sub(straight, gait->prev.at[joint]), HAIR_BENDS_PER_S2));
            hang(gait, joint, to[joint - 1], TAIL_NODE * h, pull, motion->vel);
            /* not between its legs */
            const float inside_m = vec3_dot(vec3_sub(to[joint], to[HORSE_DOCK]), going->fwd) + 0.02f * h;
            to[joint] = vec3_sub(to[joint], vec3_scale(going->fwd, fmaxf(inside_m, 0)));
            before = vec3_norm(vec3_sub(to[joint], to[joint - 1]));
        }
    }
}

Vec3 horse_lock_root(const HorsePose *pose, int32_t lock) {
    const float h = HORSE_WITHERS_M;
    const Vec3 *at = pose->at;
    if (lock == 0) {
        return vec3_add(at[HORSE_POLL], vec3_scale(pose->brow, 0.045f * h));
    }
    const float t = (float)(lock - 1) / (HORSE_LOCKS - 2); /* from the poll down to the withers */
    const Vec3 line = vec3_norm(vec3_sub(at[HORSE_POLL], at[HORSE_NECK]));
    const Vec3 crest = vec3_cross(line, pose->trunk.left);
    const Vec3 middle = t < 0.5f ? vec3_lerp(at[HORSE_POLL], at[HORSE_THROAT], 2 * t)
                                 : vec3_lerp(at[HORSE_THROAT], at[HORSE_NECK], 2 * t - 1);
    return vec3_add(middle, vec3_scale(crest, lerpf(0.055f, 0.150f, t) * h));
}

static void put_mane(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going) {
    const float h = HORSE_WITHERS_M;
    Vec3 *to = gait->pose.at;
    const Vec3 nose = vec3_norm(vec3_sub(to[HORSE_NOSE], to[HORSE_POLL]));
    const Vec3 crest = vec3_cross(vec3_norm(vec3_sub(to[HORSE_POLL], to[HORSE_NECK])), gait->pose.trunk.left);
    for (int32_t i = 0; i < HORSE_LOCKS; i++) {
        const int32_t joint = HORSE_MANE + i;
        const Vec3 root = horse_lock_root(&gait->pose, i);
        /* the neck turns with the look, the more the nearer to the head */
        const float turned = lerpf(0.7f, 0.2f, (float)i / HORSE_LOCKS) * gait->look.at;
        const float side = horse_lock_is_left(i) ? 1.0f : -1.0f;
        const float own = hash_unit(i, 1, LOCK_SALT);
        const float long_m = (horse_lock_is_left(i) ? LEFT_LOCK : 1) * lerpf(0.72f, 1.12f, own) * LOCK * h;
        const Vec3 aside = vec3_scale(vec3_sub(vec3_scale(going->left, cosf(turned)),
                                               vec3_scale(going->fwd, sinf(turned))), side);
        const Vec3 falls = i == 0 ? vec3_add(vec3_scale(nose, 0.95f), vec3_scale(gait->pose.brow, 0.11f))
                                  : vec3_add(vec3_scale(aside, 0.36f), (Vec3){ 0, 0, -0.93f });
        const Vec3 rest = vec3_add(root, vec3_scale(falls, long_m));
        /* the air wells up over the crest in waves that run along it, and lifts them */
        const float wave = 0.5f + 0.5f * sinf(TAU_F * MANE_WAVES * (gait->torn_s * TORN_HZ) + 0.75f * (float)i + 2 * own);
        const Vec3 wells = { 0, 0, WELLS_UP * going->speed_mps * wave };
        const Vec3 vel = vec3_sub(gait->hair_mps[joint - HORSE_TAIL], wells);
        const Vec3 pull = vec3_add(vec3_scale(vec3_sub(rest, gait->prev.at[joint]), MANE_SPRING_PER_S2),
                                   air_drag(motion, vel, MANE_DRAG_PER_M));
        hang(gait, joint, root, long_m, pull, motion->vel);
        const float over_m = vec3_dot(vec3_sub(to[joint], root), crest) - LIFTS * h;
        if (i == 0) { /* the forelock stays before its ears */
            const float back_m = 0.45f * long_m - vec3_dot(vec3_sub(to[joint], root), nose);
            to[joint] = vec3_add(to[joint], vec3_scale(nose, fmaxf(back_m, 0)));
        } else if (over_m > 0) {
            to[joint] = vec3_sub(to[joint], vec3_scale(crest, over_m));
        }
        const float inside_m = NECK_HALF * h - vec3_dot(vec3_sub(to[joint], root), aside);
        if (i > 0 && inside_m > 0) {
            to[joint] = vec3_add(to[joint], vec3_scale(aside, inside_m));
        }
    }
}

HorsePose horse_pose_at(const HorseGait *gait, float alpha) {
    HorsePose pose;
    const HorsePose *a = &gait->prev, *b = &gait->pose;
    for (int32_t i = 0; i < HORSE_JOINTS; i++) {
        pose.at[i] = vec3_lerp(a->at[i], b->at[i], alpha);
    }
    pose.trunk = body_axes_from(vec3_lerp(a->trunk.left, b->trunk.left, alpha),
                                vec3_lerp(a->trunk.up, b->trunk.up, alpha));
    pose.brow = vec3_norm(vec3_lerp(a->brow, b->brow, alpha));
    return pose;
}
