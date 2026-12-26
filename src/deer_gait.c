#include "deer_gait.h"

#include "fnv.h"
#include "physics_constants.h"
#include "skeleton.h"

/* Lengths as parts of the height of the withers, by eye from drawings of the skeleton. */
#define HIP_UP 0.80f
#define ELBOW_UP 0.56f
#define HALF_TRUNK 0.37f /* the middle to the hips, and to the elbows */
#define HIND_APART 0.11f
#define FORE_APART 0.095f
#define BACK_UP 0.97f
#define THIGH 0.24f
#define SHANK 0.28f
#define HIND_CANNON 0.27f
#define THIGH_AHEAD_RAD 0.50f /* the thigh slopes forward so much more than the cannon */
#define FOREARM 0.255f
#define FORE_CANNON 0.225f
#define PASTERN 0.095f
#define NECK_AHEAD 0.12f /* of the elbows */
#define NECK_UP 0.80f
#define NECK 0.52f
#define HEAD 0.30f
#define TAIL 0.17f
#define EAR 0.20f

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
#define SHOULDER_SWINGS 0.68f /* the part of the way of a fore hoof that its elbow goes too */
#define HIP_SWINGS 0.22f
#define HIND_BEHIND 0.05f
#define PACE_EASE_PER_S 5.0f

#define NECK_PER_S 5.5f
#define EAR_PER_S 14.0f
#define TAIL_PER_S 9.0f
#define GROUND_PER_S 16.0f

/* Lying down it goes on its fore knees first, then the croup follows; getting up the croup is the
 * first. The times are by eye. */
#define LIES_DOWN_S 2.4f
#define GETS_UP_S 1.5f
#define LIES_LOW 0.50f /* of the withers: so much lower the trunk is then */
#define KNEELS_LOW 0.085f

static const float BEGINS[3][HOOF_COUNT] = {
    [DEER_WALK] = { 0, 0.25f, 0.5f, 0.75f },
    [DEER_TROT] = { 0, 0.5f, 0.5f, 0 },
    [DEER_GALLOP] = { 0, 0.62f, 0.12f, 0.50f },
};

/* Standing at ease none has its feet in two exact pairs. Parts of the shoulder, ahead. */
static const float STANDS_APART[HOOF_COUNT] = { -0.09f, 0.07f, 0.06f, -0.06f };

typedef struct {
    Vec3 fwd, left;
    float speed_mps, rate_hz;
    float dt_s;
    const Terrain *terrain;
} Going;

static void choose_stride(DeerGait *gait, const DeerMotion *motion, Going *going);
static void step_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i);
static void swing_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i);
static void set_right(DeerGait *gait, const DeerMotion *motion, const Going *going);
static void fly_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i);
static Vec3 place_of(const DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i);
static void lift(DeerHoof *hoof);
static void change_lying(DeerGait *gait, const DeerBearing *bearing, float dt_s);
static float fore_down(const DeerGait *gait);
static float hind_down(const DeerGait *gait);
static void fold_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i);
static void put_trunk(DeerGait *gait, const DeerMotion *motion, const Going *going);
static void put_head(DeerGait *gait, const DeerMotion *motion, const DeerBearing *bearing,
                     const Going *going);
static void put_leg(DeerGait *gait, const Going *going, int32_t i);
static void ease(DeerEase *value, float to, float per_s, float dt_s);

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
    ease(&gait->kneel, bearing->kneels, NECK_PER_S, dt_s);
    if (motion->grounded && going.rate_hz == 0 && gait->lies <= 0) {
        set_right(gait, motion, &going);
    }
    put_trunk(gait, motion, &going);
    put_head(gait, motion, bearing, &going);
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        put_leg(gait, &going, i);
    }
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
    float per_s = walks ? going->rate_hz / (1 - gait->duty) : 1 / RESTEP_S;
    per_s *= walks && own < gait->duty ? CATCHES_UP : 1;
    hoof->swing = fminf(hoof->swing + per_s * going->dt_s, 1);
    hoof->from.x += motion->vel.x * going->dt_s;
    hoof->from.y += motion->vel.y * going->dt_s;
    const float ahead_s = walks ? 0.5f * gait->duty / going->rate_hz : 0;
    const Vec3 to = vec3_add(place_of(gait, motion, going, i), vec3_scale(motion->vel, ahead_s));
    const float t = hoof->swing, part = t * t * (3 - 2 * t);
    const float high_m =
        gait->shoulder_m * lerpf(walks ? 0.11f : 0.06f, hoof_is_fore(i) ? 0.30f : 0.24f,
                                 fminf(going->speed_mps / 8, 1));
    hoof->at.x = lerpf(hoof->from.x, to.x, part);
    hoof->at.y = lerpf(hoof->from.y, to.y, part);
    const float up_m = hoof->from.z * (1 - part) + high_m * sinf(PI_F * t);
    hoof->at.z = terrain_height(going->terrain, hoof->at.x, hoof->at.y) + up_m;
    hoof->fold = sinf(PI_F * sqrtf(t));
    if (hoof->swing >= 1) {
        hoof->planted = true;
        hoof->fold = 0;
        hoof->at.z -= up_m;
    }
}

/* standing: one at a time to where it carries best */
static void set_right(DeerGait *gait, const DeerMotion *motion, const Going *going) {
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

static float fore_down(const DeerGait *gait) {
    return smoothf(0, 0.55f, gait->lies);
}

static float hind_down(const DeerGait *gait) {
    return smoothf(0.40f, 1, gait->lies);
}

/* Between where it stood and its place under the lying body: a fore hoof is folded back under the
 * chest, a hind one lies along the belly. */
static void fold_hoof(DeerGait *gait, const DeerMotion *motion, const Going *going, int32_t i) {
    DeerHoof *hoof = &gait->hoof[i];
    const bool fore = hoof_is_fore(i);
    const float h = gait->shoulder_m, part = fore ? fore_down(gait) : hind_down(gait);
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

static void put_trunk(DeerGait *gait, const DeerMotion *motion, const Going *going) {
    const float h = gait->shoulder_m, turn = TAU_F * gait->phase, g = gait->gallops;
    const float goes = fminf(going->speed_mps, 1) * (1 - gait->flies);
    const Vec3 half = vec3_scale(going->fwd, HALF_TRUNK * h), at = motion->pos;
    const float hind_m = terrain_height(going->terrain, at.x - half.x, at.y - half.y);
    const float fore_m = terrain_height(going->terrain, at.x + half.x, at.y + half.y);
    const float over_m = motion->grounded ? 0 : at.z - terrain_height(going->terrain, at.x, at.y);
    ease(&gait->hips_m, hind_m, GROUND_PER_S, going->dt_s);
    ease(&gait->withers_m, fore_m, GROUND_PER_S, going->dt_s);
    /* twice a stride up and down; at a gallop it rocks once: the croup is up while the fore legs
     * carry, the withers while the hind ones do */
    const float bobs =
        goes * (1 - g) * (gait->pace == DEER_TROT ? 0.020f : 0.008f) * cosf(2 * turn);
    const float rocks = goes * g * 0.050f * cosf(turn - 1.0f);
    const float leaps = gait->flies * clampf(motion->vel.z / 5, -0.10f, 0.13f);
    const float low = 0.055f * g + 0.02f * (gait->neck.at < -0.5f);
    const float hips = gait->hips_m.at + over_m +
                       h * (bobs - rocks - low - leaps - LIES_LOW * hind_down(gait));
    const float withers = gait->withers_m.at + over_m +
                          h * (bobs + rocks - low + leaps - LIES_LOW * fore_down(gait) -
                               KNEELS_LOW * gait->kneel.at);
    const float bends = goes * g * 0.045f * cosf(turn + 1.9f); /* the back opens and closes */
    Vec3 *to = gait->pose.at;
    gait->pose.left = going->left;
    const Vec3 middle = { at.x, at.y, 0 };
    to[DEER_HIPS] = vec3_sub(middle, half);
    to[DEER_HIPS].z = hips + h * (BACK_UP - 0.18f);
    to[DEER_WITHERS] = vec3_add(middle, half);
    to[DEER_WITHERS].z = withers + h * (BACK_UP - 0.20f);
    to[DEER_BACK] = vec3_lerp(to[DEER_HIPS], to[DEER_WITHERS], 0.5f);
    to[DEER_BACK].z += h * (bends - 0.03f);
    const Vec3 along = vec3_norm(vec3_sub(to[DEER_WITHERS], to[DEER_HIPS]));
    to[DEER_TAIL_ROOT] = vec3_sub(to[DEER_HIPS], vec3_scale(along, 0.20f * h));
    to[DEER_TAIL_ROOT].z += 0.045f * h;
    to[DEER_NECK] = vec3_add(to[DEER_WITHERS], vec3_scale(along, NECK_AHEAD * h));
    to[DEER_NECK].z += (NECK_UP - BACK_UP + 0.22f) * h;
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        const bool fore = hoof_is_fore(i);
        const float aside_m = hoof_side(i) * (fore ? FORE_APART : HIND_APART) * h;
        Vec3 root = vec3_add(to[fore ? DEER_WITHERS : DEER_HIPS], vec3_scale(going->left, aside_m));
        root.z = (fore ? withers + ELBOW_UP * h : hips + HIP_UP * h);
        to[deer_leg_joint(i, LEG_ROOT)] = root;
    }
}

static Vec3 pointing(const Going *going, float aside_rad, float up_rad) {
    const Vec3 level =
        vec3_add(vec3_scale(going->fwd, cosf(aside_rad)), vec3_scale(going->left, sinf(aside_rad)));
    Vec3 out = vec3_scale(level, cosf(up_rad));
    out.z = sinf(up_rad);
    return out;
}

static void put_head(DeerGait *gait, const DeerMotion *motion, const DeerBearing *bearing,
                     const Going *going) {
    const float h = gait->shoulder_m, dt_s = going->dt_s, per_s = NECK_PER_S * bearing->quick;
    Vec3 *to = gait->pose.at;
    float neck_rad = bearing->neck_rad, nose_rad = bearing->nose_rad;
    if (bearing->grazes) { /* as far down as its lips need to touch the ground there */
        nose_rad = -1.35f + bearing->nose_rad;
        const Vec3 over = vec3_add(to[DEER_NECK], vec3_scale(going->fwd, 0.25f * h));
        const float under_m =
            fmaxf(terrain_height(going->terrain, over.x, over.y), bearing->lips_least_m);
        const float down_m = to[DEER_NECK].z - under_m;
        neck_rad = -asinf(clampf(down_m / h - HEAD * 0.976f - 0.04f, 0, 0.97f * NECK) / NECK);
    }
    /* it nods against its steps */
    const float nods = fminf(going->speed_mps, 1) * (gait->pace == DEER_WALK ? 0.05f : 0.03f) *
                       sinf(TAU_F * gait->phase * (gait->pace == DEER_GALLOP ? 1 : 2));
    ease(&gait->neck, neck_rad, per_s, dt_s);
    ease(&gait->nose, nose_rad, 1.3f * per_s, dt_s);
    ease(&gait->look, bearing->look_rad, per_s, dt_s);
    ease(&gait->tail, bearing->tail, TAIL_PER_S, dt_s);
    const float neck = gait->neck.at + nods, look = gait->look.at;
    const Vec3 lower = pointing(going, 0.25f * look, neck - 0.10f);
    const Vec3 upper = pointing(going, 0.65f * look, neck + 0.12f);
    const Vec3 nose = pointing(going, look, gait->nose.at);
    to[DEER_THROAT] = vec3_add(to[DEER_NECK], vec3_scale(lower, 0.5f * NECK * h));
    to[DEER_POLL] = vec3_add(to[DEER_THROAT], vec3_scale(upper, 0.5f * NECK * h));
    to[DEER_NOSE] = vec3_add(to[DEER_POLL], vec3_scale(nose, HEAD * h));
    const Vec3 brow = pointing(going, look, gait->nose.at + PI_F / 2);
    const Vec3 side = vec3_cross(brow, nose);
    gait->pose.brow = brow;
    for (int32_t i = 0; i < 2; i++) {
        ease(&gait->ear[i], bearing->ear[i], EAR_PER_S, dt_s);
        const float out = i == 0 ? 1.0f : -1.0f, turned = gait->ear[i].at;
        const Vec3 back = vec3_scale(nose, -0.55f + 0.45f * turned);
        const Vec3 tip = vec3_norm(vec3_add(vec3_scale(side, out * (0.95f - 0.25f * turned)),
                                            vec3_add(vec3_scale(brow, 0.62f), back)));
        to[DEER_EAR_LEFT + i] = vec3_add(to[DEER_POLL], vec3_scale(tip, EAR * h));
    }
    const float swings = 0.10f * sinf(TAU_F * gait->phase) * fminf(going->speed_mps, 1);
    const float up_rad = lerpf(-1.35f, 1.20f, gait->tail.at);
    Vec3 hangs = pointing(going, PI_F + swings, up_rad);
    to[DEER_TAIL_TIP] =
        vec3_add(to[DEER_TAIL_ROOT], vec3_scale(hangs, TAIL * h * (1 + 0.25f * gait->tail.at)));
    (void)motion;
}

/* The fore leg bends at the knee, which goes forward. In the hind leg stifle and hock can only bend
 * together: thigh and cannon keep their angle to each other, so the two are one bone of a triangle
 * whose other one is the shank. */
static void put_leg(DeerGait *gait, const Going *going, int32_t i) {
    const float h = gait->shoulder_m;
    const DeerHoof *hoof = &gait->hoof[i];
    Vec3 *to = &gait->pose.at[deer_leg_joint(i, LEG_ROOT)];
    const float over_m = fmaxf(to[LEG_ROOT].z - hoof->at.z, 0.2f * h);
    const float ahead_m = vec3_dot(vec3_sub(hoof->at, to[LEG_ROOT]), going->fwd);
    /* the pastern slopes back up from the hoof; it tips over it as the leg goes back, and folds */
    const float tips = 0.45f - 1.1f * fmaxf(-ahead_m / over_m, 0) - 2.1f * hoof->fold;
    Vec3 pastern = vec3_scale(going->fwd, -sinf(tips) * PASTERN * h);
    pastern.z = cosf(tips) * PASTERN * h;
    to[LEG_HOOF] = hoof->at;
    to[LEG_FETLOCK] = vec3_add(hoof->at, pastern);
    /* shoulder and pelvis swing along: the leg alone would not reach so far */
    const float swings = hoof_is_fore(i) ? SHOULDER_SWINGS : HIP_SWINGS;
    const float along_m = clampf(swings * ahead_m, -0.32f * h, 0.32f * h);
    to[LEG_ROOT] = vec3_add(to[LEG_ROOT], vec3_scale(going->fwd, along_m));
    const float both = sqrtf(THIGH * THIGH + HIND_CANNON * HIND_CANNON +
                             2 * THIGH * HIND_CANNON * cosf(THIGH_AHEAD_RAD));
    const float reach_m = 0.995f * h * (hoof_is_fore(i) ? FOREARM + FORE_CANNON : both + SHANK);
    const Vec3 leg = vec3_sub(to[LEG_FETLOCK], to[LEG_ROOT]);
    const float missing_m = fmaxf(vec3_len(leg) - reach_m, 0); /* they give, the bones do not */
    to[LEG_ROOT] = vec3_add(to[LEG_ROOT], vec3_scale(vec3_norm(leg), missing_m));
    if (hoof_is_fore(i)) {
        to[LEG_LOWER] =
            limb_middle_joint(to[LEG_ROOT], to[LEG_FETLOCK],
                              (LimbLengths){ FOREARM * h, FORE_CANNON * h }, going->fwd);
        to[LEG_UPPER] = vec3_lerp(to[LEG_ROOT], to[LEG_LOWER], 0.5f);
        return;
    }
    const Vec3 corner = limb_middle_joint(to[LEG_ROOT], to[LEG_FETLOCK],
                                          (LimbLengths){ both * h, SHANK * h }, going->fwd);
    const float thigh_rad = asinf(HIND_CANNON * sinf(THIGH_AHEAD_RAD) / both);
    const Vec3 one = vec3_norm(vec3_sub(corner, to[LEG_ROOT]));
    /* square to it in the plane of the leg */
    const Vec3 back = vec3_cross(going->left, one);
    const Vec3 thigh =
        vec3_add(vec3_scale(one, cosf(thigh_rad)), vec3_scale(back, -sinf(thigh_rad)));
    to[LEG_UPPER] = vec3_add(to[LEG_ROOT], vec3_scale(thigh, THIGH * h));
    const Vec3 shank = vec3_sub(to[LEG_FETLOCK], corner);
    to[LEG_LOWER] = vec3_add(to[LEG_UPPER], shank);
}

/* critically damped, the exact solution */
static void ease(DeerEase *value, float to, float per_s, float dt_s) {
    const float decay = expf(-per_s * dt_s), away = value->at - to;
    const float pull = (value->rate + per_s * away) * dt_s;
    value->at = to + (away + pull) * decay;
    value->rate = (value->rate - per_s * pull) * decay;
}

DeerPose deer_pose_at(const DeerGait *gait, float alpha) {
    DeerPose pose;
    for (int32_t i = 0; i < DEER_JOINTS; i++) {
        pose.at[i] = vec3_lerp(gait->prev.at[i], gait->pose.at[i], alpha);
    }
    pose.left = vec3_norm(vec3_lerp(gait->prev.left, gait->pose.left, alpha));
    pose.brow = vec3_norm(vec3_lerp(gait->prev.brow, gait->pose.brow, alpha));
    return pose;
}

uint32_t deer_gait_hash(uint32_t hash, const DeerGait *gait) {
    hash = fnv1a_bytes(hash, &gait->pose, sizeof gait->pose); /* floats only: no padding */
    hash = fnv1a_bytes(hash, &gait->phase, sizeof gait->phase);
    hash = fnv1a_bytes(hash, gait->begins, sizeof gait->begins);
    const DeerEase eases[] = { gait->kneel, gait->hips_m, gait->withers_m, gait->neck,   gait->nose,
                               gait->look,   gait->ear[0],    gait->ear[1], gait->tail };
    hash = fnv1a_bytes(hash, eases, sizeof eases);
    const float rest[] = { gait->shoulder_m, gait->duty, gait->gallops, gait->flies,
                           (float)gait->pace,  gait->lies };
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
