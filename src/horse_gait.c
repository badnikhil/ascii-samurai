#include "horse_pose.h"

#include "clock.h"
#include "fnv.h"
#include "physics_constants.h"
#include "spring.h"

#define STILL_MPS 0.06f
#define LEASH 0.62f /* of the withers: a hoof left farther behind lets go */
#define RESTEP 0.09f /* and one so far off its place is set right when it stands */
#define RESTEP_S 0.45f
#define HURRIES 0.62f /* a hoof changes its time only so much in one flight: against the usual */
#define DAWDLES 1.45f
#define REACHES 0.13f /* of the withers */
#define STEPS_ON_M 0.45f
#define GYRATION_M 0.55f /* of the trunk with neck, head and the roots of the legs, about its middle */
#define CLIMBS_PER_S 14.0f /* how fast its trunk follows the ground */
#define SETTLES_PER_S 3.4f /* far slower than any stride: it only keeps the sums from running off */
#define NECK_SPRING_PER_S2 110.0f /* taste: about 1.7 Hz, so a canter shakes it most */
#define NECK_DAMPS_PER_S 10.0f
#define LEANS 0.65f /* of what a body on one wheel would */
#define NARROWS 0.55f /* galloping its hooves come down nearly in one line */
#define PACE_EASE_PER_S 4.0f
#define BREATHES_HZ 0.20f
#define PANTS_HZ 1.6f
#define TIRES_S 12.0f
#define RECOVERS_S 40.0f
/* the stride in a jump */
#define PUSHES_OFF_AT 0.25f /* then both hind hooves are down and the fore ones up */
#define STRIDE_GIVES 0.35f  /* so much faster or slower its last strides may be */
#define CROUCHES_S 0.28f    /* before it leaves the ground */
#define CROUCHES_M 0.07f
#define LANDS_LOW_M 0.08f
#define LANDS_LOW_S 0.14f
#define FORE_LIFTS_RAD 0.16f
#define LEAP_PITCH 1.25f /* of the angle of its flight: it rocks more than it flies */
#define LEAP_PITCH_MOST_RAD 0.52f
#define LEAP_PER_S 15.0f
#define SECOND_FORE_SWUNG 0.80f /* as the first one lands: so much of its way is done, */
#define HIND_SWUNG 0.40f        /* and of that of the hind ones */
#define SITS_RAD 0.20f          /* it refuses: on its haunches */

/* Speeds of a pony of 135 cm. Walk to trot near 2 m/s, trot to gallop at 4 to 5 (Clayton and Hobbs
 * 2019); dressage horses canter at 3.3 to 6.0. */
const HorseSpeeds HORSE_SPEEDS[HORSE_PACES] = {
    [HORSE_WALK] = { 0, 1.4f, 2.0f },
    [HORSE_TROT] = { 1.8f, 3.2f, 4.6f },
    [HORSE_CANTER] = { 3.9f, 5.4f, 7.0f },
    [HORSE_GALLOP] = { 6.6f, 9.6f, 11.0f },
};

typedef struct {
    float comes[HOOF_COUNT]; /* left hind, left fore, right hind, right fore */
    float duty_slow[2], duty_fast[2]; /* hind, fore */
    float rate_hz, rate_per_mps;
    float hind_up, fore_up; /* of the withers: how high the hoof is lifted */
} HorseStride;

/* Canter and gallop on the right lead. Order and moments after Hildebrand (1965, 1977) and Clayton
 * (1994, 1995), duty factors after Clayton and Hobbs; see horse.md. */
static const HorseStride STRIDES[HORSE_PACES] = {
    [HORSE_WALK] = { { 0, 0.25f, 0.50f, 0.75f }, { 0.68f, 0.68f }, { 0.60f, 0.60f },
                     0.42f, 0.38f, 0.055f, 0.075f },
    [HORSE_TROT] = { { 0, 0.50f, 0.50f, 0 }, { 0.46f, 0.48f }, { 0.34f, 0.35f },
                     1.32f, 0.08f, 0.10f, 0.13f },
    [HORSE_CANTER] = { { 0, 0.27f, 0.27f, 0.49f }, { 0.39f, 0.38f }, { 0.31f, 0.30f },
                       1.52f, 0.05f, 0.15f, 0.19f },
    [HORSE_GALLOP] = { { 0, 0.33f, 0.12f, 0.50f }, { 0.27f, 0.27f }, { 0.20f, 0.20f },
                       1.50f, 0.08f, 0.21f, 0.25f },
};
/* standing at ease none has its feet in two exact pairs */
static const float STANDS_APART[HOOF_COUNT] = { -0.06f, 0.03f, 0.05f, -0.04f };

static void choose_stride(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going);
static float stride_for_jump(const HorseGait *gait, const HorseMotion *motion);
static void meet_jump(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going);
static void step_hoof(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going,
                      int32_t i);
static void lift(HorseGait *gait, const HorseMotion *motion, int32_t i);
static void swing_hoof(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going,
                       int32_t i);
static void set_right(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going);
static void move_trunk(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going);
static void breathe(HorseGait *gait, float dt_s);
static Vec3 place_of(const HorseGait *gait, const HorseMotion *motion, const HorseGoing *going,
                     int32_t i);

float horse_stride_hz(HorsePace pace, float speed_mps) {
    return STRIDES[pace].rate_hz + STRIDES[pace].rate_per_mps * speed_mps;
}

float horse_ground_m(const EntitySurroundings *around, Vec2 at, float from_m) {
    const float land_m = terrain_height(around->terrain, at.x, at.y);
    if (!around->colliders) {
        return land_m;
    }
    const TopQuery query = { at, 0.05f, 0, from_m, from_m + STEPS_ON_M };
    return fmaxf(land_m, top_under_m(around->colliders, &query));
}

static HorseGoing going_of(const HorseMotion *motion, const EntitySurroundings *around, float dt_s) {
    const float c = cosf(motion->heading_rad), s = sinf(motion->heading_rad);
    return (HorseGoing){ { c, s, 0 }, { -s, c, 0 }, hypotf(motion->vel.x, motion->vel.y), dt_s,
                         around };
}

void horse_gait_stand(HorseGait *gait, const HorseMotion *motion, const EntitySurroundings *around) {
    *gait = (HorseGait){ .duty = { 0.7f, 0.7f }, .neck = { 0.8f, 0 }, .nose = { -0.8f, 0 } };
    const HorseGoing going = going_of(motion, around, 1);
    gait->croup_m.at = gait->withers_m.at =
        horse_ground_m(around, (Vec2){ motion->pos.x, motion->pos.y }, motion->pos.z);
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        gait->hoof[i] = (HorseHoof){ .at = place_of(gait, motion, &going, i),
                                     .comes = STRIDES[HORSE_WALK].comes[i],
                                     .planted = true };
    }
    const HorseBearing rests = { .neck_rad = 0.8f, .nose_rad = -0.8f, .quick = 1 };
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) { /* until its hair hangs */
        horse_gait_step(gait, motion, &rests, around, 1.0f / SIM_HZ);
    }
    gait->prev = gait->pose;
}

void horse_gait_step(HorseGait *gait, const HorseMotion *motion, const HorseBearing *bearing,
                     const EntitySurroundings *around, float dt_s) {
    const HorseGoing going = going_of(motion, around, dt_s);
    gait->prev = gait->pose;
    choose_stride(gait, motion, &going);
    meet_jump(gait, motion, &going);
    for (int32_t i = 0; i < HOOF_COUNT && !horse_flies(motion); i++) {
        step_hoof(gait, motion, &going, i);
    }
    if (gait->rate_hz == 0) {
        set_right(gait, motion, &going);
    }
    move_trunk(gait, motion, &going);
    breathe(gait, dt_s);
    horse_pose_put(gait, motion, bearing, &going);
}

static void choose_stride(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going) {
    const HorseStride *stride = &STRIDES[motion->pace];
    const HorseSpeeds *speeds = &HORSE_SPEEDS[motion->pace];
    const float eases = 1 - expf(-PACE_EASE_PER_S * going->dt_s);
    gait->gallops += ((motion->pace >= HORSE_CANTER) - gait->gallops) * eases;
    gait->rate_hz = going->speed_mps < STILL_MPS ? 0 : horse_stride_hz(motion->pace, going->speed_mps);
    const float fast = clampf((going->speed_mps - speeds->slowest_mps) /
                                  (speeds->fastest_mps - speeds->slowest_mps), 0, 1);
    for (int32_t k = 0; k < 2; k++) {
        const float duty = lerpf(stride->duty_slow[k], stride->duty_fast[k], fast);
        gait->duty[k] += (duty - gait->duty[k]) * eases;
    }
    gait->rate_hz *= stride_for_jump(gait, motion);
    gait->phase += horse_flies(motion) ? 0 : gait->rate_hz * going->dt_s;
    gait->phase -= floorf(gait->phase);
}

/* Its last strides are a little longer or shorter, so that it stands on its hind hooves where it
 * leaves the ground: against the usual rate. */
static float stride_for_jump(const HorseGait *gait, const HorseMotion *motion) {
    if (!motion->jump || motion->jump->does != HORSE_JUMP_GATHERS || gait->rate_hz <= 0) {
        return 1;
    }
    const float usual = fmaxf(gait->rate_hz * motion->jump->takes_off_s, 0.05f); /* strides left */
    float until = PUSHES_OFF_AT - gait->phase;
    until -= floorf(until);
    const float strides = until + fmaxf(roundf(usual - until), 0);
    return clampf(strides / usual, 1 - STRIDE_GIVES, 1 + STRIDE_GIVES);
}

/* The first fore hoof is down, the other comes after it, then the hind ones: so a canter begins. */
static void land(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going) {
    const int32_t first = motion->leads_left ? HOOF_RIGHT_FORE : HOOF_LEFT_FORE;
    gait->phase = STRIDES[motion->pace].comes[HOOF_LEFT_FORE];
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        HorseHoof *hoof = &gait->hoof[i];
        lift(gait, motion, i);
        hoof->swing = hoof_is_fore(i) ? SECOND_FORE_SWUNG : HIND_SWUNG;
        if (i == first) {
            hoof->comes = gait->phase;
            hoof->swing = 1;
            hoof->planted = true;
            hoof->at.z = horse_ground_m(going->around, (Vec2){ hoof->at.x, hoof->at.y }, motion->pos.z);
        }
    }
}

static void meet_jump(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going) {
    const HorseJump *jump = motion->jump;
    if (!jump) {
        return;
    }
    if (jump->does == HORSE_JUMP_FLIES && gait->jumps != HORSE_JUMP_FLIES) {
        for (int32_t i = 0; i < HOOF_COUNT; i++) {
            gait->hoof[i].planted = false;
        }
    } else if (jump->does == HORSE_JUMP_LANDS && gait->jumps == HORSE_JUMP_FLIES) {
        land(gait, motion, going);
    }
    const bool gathers = jump->does == HORSE_JUMP_GATHERS && jump->takes_off_s < CROUCHES_S;
    const bool gives = jump->does == HORSE_JUMP_LANDS && jump->since_s < LANDS_LOW_S;
    float to_rad = jump->refuses ? SITS_RAD : gathers ? FORE_LIFTS_RAD : 0;
    if (horse_flies(motion)) {
        const float climbs_rad = LEAP_PITCH * atan2f(motion->vel.z, going->speed_mps);
        to_rad = clampf(climbs_rad, -LEAP_PITCH_MOST_RAD, LEAP_PITCH_MOST_RAD);
    }
    const float low_m = gathers ? CROUCHES_M : gives ? LANDS_LOW_M : jump->refuses ? CROUCHES_M : 0;
    spring_step(&gait->leap_rad.at, &gait->leap_rad.rate, to_rad, LEAP_PER_S, going->dt_s);
    spring_step(&gait->crouch_m.at, &gait->crouch_m.rate, -low_m, LEAP_PER_S, going->dt_s);
}

/* 0..1: how much of the stride has gone since it came down, or since it will have */
static float since_down(const HorseGait *gait, int32_t i) {
    const float since = gait->phase - gait->hoof[i].comes;
    return since - floorf(since);
}

static void step_hoof(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going,
                      int32_t i) {
    HorseHoof *hoof = &gait->hoof[i];
    if (!hoof->planted) {
        swing_hoof(gait, motion, going, i);
        return;
    }
    const Vec3 home = place_of(gait, motion, going, i);
    const bool is_left_behind =
        hypotf(hoof->at.x - home.x, hoof->at.y - home.y) > LEASH * HORSE_WITHERS_M;
    const bool has_carried = gait->rate_hz > 0 && since_down(gait, i) >= gait->duty[hoof_is_fore(i)];
    if (has_carried || is_left_behind) {
        lift(gait, motion, i);
    }
}

/* In the air it takes the time of the pace that is asked for now, or comes as near to it as it can:
 * so one pace goes over into another through strides that are neither. */
static void lift(HorseGait *gait, const HorseMotion *motion, int32_t i) {
    HorseHoof *hoof = &gait->hoof[i];
    hoof->planted = false;
    hoof->from = (Vec3){ hoof->at.x, hoof->at.y, 0 };
    hoof->swing = 0;
    const int32_t of_right_lead = motion->leads_left && motion->pace >= HORSE_CANTER ? i ^ 2 : i;
    const float air = 1 - gait->duty[hoof_is_fore(i)];
    float left = STRIDES[motion->pace].comes[of_right_lead] - gait->phase;
    left = clampf(left - floorf(left), HURRIES * air, DAWDLES * air);
    hoof->comes = gait->phase + left;
    hoof->comes -= floorf(hoof->comes);
}

/* Seen from the body, which carries its start along: so it never trails farther behind than it was
 * when it let go. */
static void swing_hoof(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going,
                       int32_t i) {
    HorseHoof *hoof = &gait->hoof[i];
    const HorseStride *stride = &STRIDES[motion->pace];
    const bool walks = gait->rate_hz > 0;
    const float turned = walks ? gait->rate_hz * going->dt_s : 0;
    const float left = 1 - since_down(gait, i); /* of the stride, until it is down */
    hoof->swing += walks ? (1 - hoof->swing) * fminf(turned / (left + turned), 1)
                         : going->dt_s / RESTEP_S;
    const bool is_down = walks ? left > 0.95f || hoof->swing > 0.999f : hoof->swing >= 1;
    hoof->swing = is_down ? 1 : hoof->swing;
    hoof->from.x += motion->vel.x * going->dt_s;
    hoof->from.y += motion->vel.y * going->dt_s;
    const float ahead_s = walks ? 0.5f * gait->duty[hoof_is_fore(i)] / gait->rate_hz : 0;
    const Vec3 to = vec3_add(place_of(gait, motion, going, i), vec3_scale(motion->vel, ahead_s));
    const float t = hoof->swing, part = t * t * (3 - 2 * t);
    const float up = !walks ? 0.035f : hoof_is_fore(i) ? stride->fore_up : stride->hind_up;
    /* running it reaches out farther than it will land, and comes back to meet the ground */
    const float reach_m = REACHES * HORSE_WITHERS_M * gait->gallops * walks * sinf(PI_F * t * t);
    hoof->at.x = lerpf(hoof->from.x, to.x, part) + going->fwd.x * reach_m;
    hoof->at.y = lerpf(hoof->from.y, to.y, part) + going->fwd.y * reach_m;
    hoof->at.z = horse_ground_m(going->around, (Vec2){ hoof->at.x, hoof->at.y }, motion->pos.z) +
                 up * HORSE_WITHERS_M * sinf(PI_F * powf(t, 0.8f));
    hoof->planted = is_down;
}

/* standing: one at a time to where it carries best */
static void set_right(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going) {
    int32_t worst = -1;
    float worst_m = RESTEP * HORSE_WITHERS_M;
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        if (!gait->hoof[i].planted) {
            return;
        }
        const Vec3 home = place_of(gait, motion, going, i);
        const float off_m = hypotf(gait->hoof[i].at.x - home.x, gait->hoof[i].at.y - home.y);
        if (off_m > worst_m) {
            worst_m = off_m;
            worst = i;
        }
    }
    if (worst >= 0) {
        lift(gait, motion, worst);
    }
}

/* A hoof that is down pushes with a half sine over its time (Witte and others 2004), together they
 * carry its weight through the stride: what is over lifts the trunk, what is missing lets it fall,
 * and fore against hind tips it. So a trot bounces twice a stride, a canter rocks once, and after
 * the last fore hoof it flies. */
static void move_trunk(HorseGait *gait, const HorseMotion *motion, const HorseGoing *going) {
    const float h = HORSE_WITHERS_M, dt_s = going->dt_s;
    float lifts = 0, tips_m = 0; /* in weights */
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        const bool fore = hoof_is_fore(i);
        const float duty = gait->duty[fore], since = since_down(gait, i);
        const float carries = 0.5f * (fore ? FORE_CARRIES : 1 - FORE_CARRIES);
        const float push = since < duty ? carries * PI_F / (2 * duty) * sinf(PI_F * since / duty) : 0;
        lifts += push;
        tips_m += push * h * ((fore ? ELBOW_AHEAD : HIP_AHEAD) - MASS_AHEAD);
    }
    /* in the air no hoof pushes, and its fall is in motion->pos */
    const float goes =
        clampf(going->speed_mps - 0.3f, 0, 1) * (gait->rate_hz > 0 && !horse_flies(motion));
    const float up_mps2 = goes * GRAVITY_MPS2 * (lifts - 1);
    const float tip_radps2 = goes * GRAVITY_MPS2 * tips_m / (GYRATION_M * GYRATION_M);
    gait->rise_m.rate += up_mps2 * dt_s;
    gait->pitch_rad.rate += tip_radps2 * dt_s;
    spring_step(&gait->rise_m.at, &gait->rise_m.rate, 0, SETTLES_PER_S, dt_s);
    spring_step(&gait->pitch_rad.at, &gait->pitch_rad.rate, 0, SETTLES_PER_S, dt_s);
    /* its neck is a rod whose lower end goes up and down with the withers */
    const float shakes_mps2 = up_mps2 + tip_radps2 * ELBOW_AHEAD * h;
    gait->nod_rad.rate -= (NECK_SPRING_PER_S2 * gait->nod_rad.at + NECK_DAMPS_PER_S * gait->nod_rad.rate +
                           shakes_mps2 / (NECK_LONG * h)) * dt_s;
    gait->nod_rad.at += gait->nod_rad.rate * dt_s;
    const float into_curve = atanf(going->speed_mps * motion->turn_radps / GRAVITY_MPS2);
    spring_step(&gait->lean_rad.at, &gait->lean_rad.rate, -LEANS * into_curve - gait->laden_rad, 6,
                dt_s);
    /* a spring trails a steady way by 2 / omega, so it is told what comes so much later: else on a
     * steep bank the horse sinks to its knees going up and leaves its legs behind going down */
    const Vec3 at = vec3_add(motion->pos, vec3_scale(motion->vel, 2 / CLIMBS_PER_S));
    const Vec3 half = vec3_scale(going->fwd, 0.33f * h);
    const Vec2 croup = { at.x - half.x, at.y - half.y }, withers = { at.x + half.x, at.y + half.y };
    /* what it leaps over does not lift it */
    const bool leaps = motion->jump && motion->jump->does != HORSE_JUMP_NOT;
    const EntitySurroundings bare = { going->around->terrain, NULL };
    const EntitySurroundings *under = leaps ? &bare : going->around;
    spring_step(&gait->croup_m.at, &gait->croup_m.rate, horse_ground_m(under, croup, at.z),
                CLIMBS_PER_S, dt_s);
    spring_step(&gait->withers_m.at, &gait->withers_m.rate, horse_ground_m(under, withers, at.z),
                CLIMBS_PER_S, dt_s);
}

static void breathe(HorseGait *gait, float dt_s) {
    const float to = gait->gallops * (gait->rate_hz > 0);
    gait->out_of_breath += (to - gait->out_of_breath) * dt_s / (to > 0.5f ? TIRES_S : RECOVERS_S);
    /* cantering it breathes once a stride, whether it wants to or not */
    const float free_hz = lerpf(BREATHES_HZ, PANTS_HZ, gait->out_of_breath);
    gait->breath += lerpf(free_hz, gait->rate_hz, to) * dt_s;
    gait->breath -= floorf(gait->breath);
}

float horse_flanks(const HorseGait *gait) {
    const float t = gait->breath;
    return t < 0.45f ? smoothf(0, 0.45f, t) : 1 - smoothf(0.45f, 0.95f, t);
}

/* on the ground, straight under where the leg is joined */
static Vec3 place_of(const HorseGait *gait, const HorseMotion *motion, const HorseGoing *going,
                     int32_t i) {
    const bool fore = hoof_is_fore(i);
    const float h = HORSE_WITHERS_M, stands = fmaxf(1 - 2 * going->speed_mps, 0);
    const float along_m = ((fore ? ELBOW_AHEAD + 0.01f : HIP_AHEAD - 0.04f) + STANDS_APART[i] * stands) * h;
    const float apart = (fore ? FORE_APART : HIND_APART) * (1 - NARROWS * gait->gallops);
    const Vec3 off = vec3_add(vec3_scale(going->fwd, along_m),
                              vec3_scale(going->left, hoof_side(i) * apart * h));
    Vec3 at = vec3_add(motion->pos, off);
    at.z = horse_ground_m(going->around, (Vec2){ at.x, at.y }, motion->pos.z);
    return at;
}

uint32_t horse_gait_hash(uint32_t hash, const HorseGait *gait) {
    hash = fnv1a_bytes(hash, &gait->pose, sizeof gait->pose); /* floats only: no padding */
    hash = fnv1a_bytes(hash, &gait->phase, sizeof gait->phase);
    return fnv1a_bytes(hash, &gait->rise_m, sizeof gait->rise_m);
}
