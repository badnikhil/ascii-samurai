#include "deer_pose.h"

#include "fnv.h"
#include "physics_constants.h"


/* Gait changes at equal Froude numbers v^2 / g h, and the strides of animals that run: Alexander
 * and Jayes (1983). The two powers are quoted from memory: h * 2.4 F^0.34 with the feet of a pair
 * by turns, 1.9 F^0.40 at a gallop; the share on the ground 0.52 F^-0.14 and 0.53 F^-0.28. */
#define WALK_TO_TROT 0.5f
#define TROT_TO_GALLOP 2.5f
#define KEEPS_PACE 0.15f /* either way of these */
#define STILL_MPS 0.06f
#define LONGEST_STANCE 0.72f /* of the shoulder: farther no leg reaches from front to back */
#define LEASH 0.60f          /* a hoof left farther behind lets go */
#define RESTEP 0.10f         /* and one so far off its place is set right when it stands */
#define RESTEP_S 0.32f
#define CATCHES_UP 3.0f       /* a hoof that is late */
#define HIND_BEHIND 0.05f
#define PACE_EASE_PER_S 5.0f


/* Lying down it goes on its fore knees first, then the croup follows; getting up the croup is the
 * first. The times are by eye. */
#define LIES_DOWN_S 2.4f
#define GETS_UP_S 1.5f

#define STAMP_UP 0.17f
#define STAMP_S 0.38f
/* breaths a second, lying in the shade and after a gallop; by eye */
#define BREATHES_HZ 0.38f
#define PANTS_HZ 1.7f
#define TIRES_S 5.0f
#define RECOVERS_S 25.0f

static const float BEGINS[3][HOOF_COUNT] = {
    [DEER_WALK] = { 0, 0.25f, 0.5f, 0.75f },
    [DEER_TROT] = { 0, 0.5f, 0.5f, 0 },
    [DEER_GALLOP] = { 0, 0.62f, 0.12f, 0.50f },
};

/* Standing at ease none has its feet in two exact pairs. Parts of the shoulder, ahead. */
static const float STANDS_APART[HOOF_COUNT] = { -0.09f, 0.07f, 0.06f, -0.06f };

static void choose_stride(DeerGait *gait, const DeerMotion *motion, Going *going);
static void step_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i);
static void swing_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i);
static void set_right(DeerGait *gait, const DeerMotion *motion, const Going *going, bool stamps);
static void fly_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i);
static Vec3 place_of(const DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i);
static void lift(DeerHoof *hoof);
static void breathe(DeerGait *gait, float dt_s);
static void change_lying(DeerGait *gait, const DeerBearing *bearing, float dt_s);
static void fold_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i);

float deer_stride_m(float shoulder_m, float speed_mps) {
    const float leg_m = shoulder_m * HIP_UP;
    const float froude = speed_mps * speed_mps / (GRAVITY_MPS2 * leg_m);
    return froude < TROT_TO_GALLOP ? leg_m * 2.4f * powf(froude, 0.34f)
                                   : leg_m * 1.9f * powf(froude, 0.40f);
}

DeerPace deer_pace_at(float shoulder_m, float speed_mps, DeerPace before) {
    const float froude = speed_mps * speed_mps / (GRAVITY_MPS2 * shoulder_m * HIP_UP);
    const float trots = WALK_TO_TROT * (before >= DEER_TROT ? 1 - KEEPS_PACE : 1 + KEEPS_PACE);
    const float gallops =
        TROT_TO_GALLOP * (before == DEER_GALLOP ? 1 - KEEPS_PACE : 1 + KEEPS_PACE);
    return froude > gallops ? DEER_GALLOP : froude > trots ? DEER_TROT : DEER_WALK;
}

void deer_gait_stand(DeerGait *gait, float shoulder_m, const DeerMotion *motion,
                     const Terrain *terrain) {
    *gait = (DeerGait){ .shoulder_m = shoulder_m, .duty = 0.7f };
    const float c = cosf(motion->heading_rad), s = sinf(motion->heading_rad);
    const Going going = { .fwd = { c, s, 0 }, .left = { -s, c, 0 }, .dt_s = 1, .terrain = terrain };
    const Vec3 half = vec3_scale(going.fwd, HALF_TRUNK * shoulder_m), at = motion->pos;
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        gait->begins[i] = BEGINS[DEER_WALK][i];
        gait->hoof[i] = (DeerHoof){ .at = place_of(gait, motion, &going, i), .planted = true };
    }
    gait->hips_m.at = terrain_height(terrain, at.x - half.x, at.y - half.y);
    gait->withers_m.at = terrain_height(terrain, at.x + half.x, at.y + half.y);
    gait->neck.at = 0.9f;
    gait->nose.at = -0.4f;
    const DeerBearing rests = { .neck_rad = 0.9f, .nose_rad = -0.4f, .quick = 1 };
    deer_gait_step(gait, motion, &rests, terrain, 1e-3f);
    gait->prev = gait->pose;
}

void deer_gait_step(DeerGait *gait, const DeerMotion *motion, const DeerBearing *bearing,
                    const Terrain *terrain, float dt_s) {
    const float c = cosf(motion->heading_rad), s = sinf(motion->heading_rad);
    Going going = { .fwd = { c, s, 0 },
                    .left = { -s, c, 0 },
                    .speed_mps = hypotf(motion->vel.x, motion->vel.y),
                    .dt_s = dt_s,
                    .terrain = terrain };
    gait->prev = gait->pose;
    choose_stride(gait, motion, &going);
    const bool was_up = gait->lies <= 0;
    change_lying(gait, bearing, dt_s);
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        if (was_up && gait->lies > 0) {
            gait->hoof[i].from = gait->hoof[i].at; /* where it will stand again */
        }
        if (motion->grounded && gait->lies > 0) {
            fold_hoof(gait, motion, &going, i);
        } else if (motion->grounded) {
            step_hoof(gait, motion, &going, i);
        } else {
            fly_hoof(gait, motion, &going, i);
        }
    }
    breathe(gait, dt_s);
    if (motion->grounded && going.rate_hz == 0 && gait->lies <= 0) {
        set_right(gait, motion, &going, bearing->stamps);
    }
    deer_pose_put(gait, motion, bearing, &going);
}

static void choose_stride(DeerGait *gait, const DeerMotion *motion, Going *going) {
    const float eases = 1 - expf(-PACE_EASE_PER_S * going->dt_s);
    gait->pace = deer_pace_at(gait->shoulder_m, going->speed_mps, gait->pace);
    gait->gallops += ((gait->pace == DEER_GALLOP) - gait->gallops) * eases;
    gait->flies += (!motion->grounded - gait->flies) * fminf(2 * eases, 1);
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        const float gap = remainderf(BEGINS[gait->pace][i] - gait->begins[i], 1);
        gait->begins[i] = gait->begins[i] + gap * eases;
        gait->begins[i] -= floorf(gait->begins[i]);
    }
    if (going->speed_mps < STILL_MPS || !motion->grounded) {
        return;
    }
    const float leg_m = gait->shoulder_m * HIP_UP;
    const float froude = going->speed_mps * going->speed_mps / (GRAVITY_MPS2 * leg_m);
    const float stride_m = deer_stride_m(gait->shoulder_m, going->speed_mps);
    const float down =
        gait->pace == DEER_GALLOP ? 0.53f * powf(froude, -0.28f) : 0.52f * powf(froude, -0.14f);
    going->rate_hz = going->speed_mps / stride_m;
    gait->duty = clampf(fminf(down, LONGEST_STANCE * gait->shoulder_m / stride_m), 0.1f, 0.78f);
    gait->phase += going->rate_hz * going->dt_s;
    gait->phase -= floorf(gait->phase);
}

/* Down for the first part of its own stride, then through the air to where the body will be over
 * it in the middle of the next stance. */
static void step_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i) {
    DeerHoof *hoof = &gait->hoof[i];
    float own = gait->phase - gait->begins[i];
    own -= floorf(own);
    const bool is_stance = own < gait->duty;
    const Vec3 home = place_of(gait, motion, going, i);
    if (hoof->planted) {
        const float off_m = hypotf(hoof->at.x - home.x, hoof->at.y - home.y);
        const bool lets_go = off_m > LEASH * gait->shoulder_m;
        if ((going->rate_hz > 0 && !is_stance) || lets_go) {
            lift(hoof);
        }
        return;
    }
    swing_hoof(gait, motion, going, i);
}

/* Seen from the body, which carries its start along: so it never trails farther behind than it
 * was when it let go. */
static void swing_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i) {
    DeerHoof *hoof = &gait->hoof[i];
    const bool walks = going->rate_hz > 0;
    float own = gait->phase - gait->begins[i];
    own -= floorf(own);
    float per_s = walks ? going->rate_hz / (1 - gait->duty)
                  : gait->stamping ? 1 / STAMP_S
                                   : 1 / RESTEP_S;
    per_s *= walks && own < gait->duty ? CATCHES_UP : 1;
    hoof->swing = fminf(hoof->swing + per_s * going->dt_s, 1);
    hoof->from.x += motion->vel.x * going->dt_s;
    hoof->from.y += motion->vel.y * going->dt_s;
    const float ahead_s = walks ? 0.5f * gait->duty / going->rate_hz : 0;
    const Vec3 to = vec3_add(place_of(gait, motion, going, i), vec3_scale(motion->vel, ahead_s));
    const float t = hoof->swing, part = t * t * (3 - 2 * t);
    const float high_m =
        gait->shoulder_m * lerpf(walks            ? 0.11f
                                 : gait->stamping ? STAMP_UP
                                                  : 0.06f,
                                 hoof_is_fore(i) ? 0.30f : 0.24f,
                                 fminf(going->speed_mps / 8, 1));
    hoof->at.x = lerpf(hoof->from.x, to.x, part);
    hoof->at.y = lerpf(hoof->from.y, to.y, part);
    const float up_m = hoof->from.z * (1 - part) + high_m * sinf(PI_F * t);
    hoof->at.z = terrain_height(going->terrain, hoof->at.x, hoof->at.y) + up_m;
    hoof->fold = sinf(PI_F * sqrtf(t));
    if (hoof->swing >= 1) {
        gait->stamping = false;
        hoof->planted = true;
        hoof->fold = 0;
        hoof->at.z -= up_m;
    }
}

/* standing: one at a time to where it carries best */
static void set_right(DeerGait *gait, const DeerMotion *motion, const Going *going, bool stamps) {
    int32_t worst = -1;
    float worst_m = RESTEP * gait->shoulder_m;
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
    if (worst < 0 && stamps) {
        worst = gait->shift.at > 0 ? HOOF_RIGHT_FORE : HOOF_LEFT_FORE; /* the one without load */
        gait->stamping = true;
    }
    if (worst >= 0) {
        lift(&gait->hoof[worst]);
    }
}

/* In a jump: the hind legs trail where they pushed, the fore ones are tucked under the chest;
 * coming down the fore ones reach for the ground and the hind ones come forward. */
static void fly_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i) {
    DeerHoof *hoof = &gait->hoof[i];
    const float h = gait->shoulder_m, falls = clampf(0.5f - motion->vel.z / 4, 0, 1);
    const bool fore = hoof_is_fore(i);
    const float ahead = fore ? lerpf(0.10f, 0.30f, falls) : lerpf(-0.38f, 0.02f, falls);
    const float up = fore ? lerpf(0.30f, 0.06f, falls) : lerpf(0.12f, 0.22f, falls);
    Vec3 to = place_of(gait, motion, going, i);
    to = vec3_add(to, vec3_scale(going->fwd, ahead * h));
    to.z = motion->pos.z + up * h;
    const Vec3 along = vec3_scale(motion->vel, going->dt_s);
    hoof->at = vec3_lerp(vec3_add(hoof->at, along), to, 1 - expf(-11 * going->dt_s));
    hoof->at.z = fmaxf(hoof->at.z, terrain_height(going->terrain, hoof->at.x, hoof->at.y));
    hoof->fold += ((fore ? 1 - falls : 0.8f) - hoof->fold) * (1 - expf(-14 * going->dt_s));
    hoof->from = hoof->at;
    hoof->from.z -= terrain_height(going->terrain, hoof->at.x, hoof->at.y);
    hoof->swing = 0.6f;
    hoof->planted = false;
}

static void change_lying(DeerGait *gait, const DeerBearing *bearing, float dt_s) {
    const bool may = bearing->lies && gait->hoof[0].planted && gait->hoof[1].planted &&
                     gait->hoof[2].planted && gait->hoof[3].planted;
    if (bearing->lies && (may || gait->lies > 0)) {
        gait->lies = fminf(gait->lies + dt_s / LIES_DOWN_S, 1);
    } else {
        const float hurry = fmaxf(2 * bearing->quick - 1, 1); /* in a fright it is up at once */
        gait->lies = fmaxf(gait->lies - hurry * dt_s / GETS_UP_S, 0);
    }
}

static void breathe(DeerGait *gait, float dt_s) {
    const float to = gait->gallops;
    gait->out_of_breath += (to - gait->out_of_breath) * dt_s / (to > 0.5f ? TIRES_S : RECOVERS_S);
    gait->breath += lerpf(BREATHES_HZ, PANTS_HZ, gait->out_of_breath) * dt_s;
    gait->breath -= floorf(gait->breath);
}

/* in a little faster than out, and then a pause */
float deer_flanks(const DeerGait *gait) {
    const float t = gait->breath;
    return t < 0.4f ? smoothf(0, 0.4f, t) : 1 - smoothf(0.4f, 0.9f, t);
}

float deer_fore_down(const DeerGait *gait) {
    return smoothf(0, 0.55f, gait->lies);
}

float deer_hind_down(const DeerGait *gait) {
    return smoothf(0.40f, 1, gait->lies);
}

/* Between where it stood and its place under the lying body: a fore hoof is folded back under the
 * chest, a hind one lies along the belly. */
static void fold_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i) {
    DeerHoof *hoof = &gait->hoof[i];
    const bool fore = hoof_is_fore(i);
    const float h = gait->shoulder_m, part = fore ? deer_fore_down(gait) : deer_hind_down(gait);
    const float along_m = (fore ? 0.255f : -0.09f) * h;
    const float aside_m = hoof_side(i) * (fore ? 0.9f * FORE_APART : 1.35f * HIND_APART) * h;
    Vec3 to = vec3_add(motion->pos,
                       vec3_add(vec3_scale(going->fwd, along_m), vec3_scale(going->left, aside_m)));
    to.z = terrain_height(going->terrain, to.x, to.y) + 0.03f * h;
    hoof->at = vec3_lerp(hoof->from, to, part);
    hoof->at.z += 0.05f * h * sinf(PI_F * part);
    hoof->fold = (fore ? 1.0f : -0.4f) * part;
    hoof->swing = 0;
    hoof->planted = part <= 0;
}

/* on the ground, straight under where the leg is joined */
static Vec3 place_of(const DeerGait *gait, const DeerMotion *motion, const Going *going,
                     int32_t i) {
    const float h = gait->shoulder_m,
                along_m = (hoof_is_fore(i) ? HALF_TRUNK : -HALF_TRUNK - HIND_BEHIND) * h +
                          STANDS_APART[i] * h * fmaxf(1 - 2 * going->speed_mps, 0);
    const float aside_m = hoof_side(i) * (hoof_is_fore(i) ? FORE_APART : HIND_APART) * h;
    Vec3 at = vec3_add(motion->pos,
                       vec3_add(vec3_scale(going->fwd, along_m), vec3_scale(going->left, aside_m)));
    at.z = terrain_height(going->terrain, at.x, at.y);
    return at;
}

static void lift(DeerHoof *hoof) {
    hoof->planted = false;
    hoof->from = (Vec3){ hoof->at.x, hoof->at.y, 0 };
    hoof->swing = 0;
}

uint32_t deer_gait_hash(uint32_t hash, const DeerGait *gait) {
    hash = fnv1a_bytes(hash, &gait->pose, sizeof gait->pose); /* floats only: no padding */
    hash = fnv1a_bytes(hash, &gait->phase, sizeof gait->phase);
    hash = fnv1a_bytes(hash, gait->begins, sizeof gait->begins);
    const DeerEase eases[] = { gait->curl, gait->shift, gait->kneel, gait->hips_m, gait->withers_m,
                               gait->neck,   gait->nose,
                               gait->look,   gait->ear[0],    gait->ear[1], gait->tail };
    hash = fnv1a_bytes(hash, eases, sizeof eases);
    const float rest[] = { gait->shoulder_m, gait->duty, gait->gallops, gait->flies,
                           (float)gait->pace,  gait->lies,
                           gait->breath,       gait->out_of_breath,
                           (float)gait->stamping };
    hash = fnv1a_bytes(hash, rest, sizeof rest);
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        const DeerHoof *hoof = &gait->hoof[i];
        hash = fnv1a_bytes(hash, &hoof->at, sizeof hoof->at);
        hash = fnv1a_bytes(hash, &hoof->from, sizeof hoof->from);
        const float more[] = { hoof->swing, hoof->fold, (float)hoof->planted };
        hash = fnv1a_bytes(hash, more, sizeof more);
    }
    return hash;
}
