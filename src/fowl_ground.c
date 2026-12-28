/* One bird on its feet. Sparrows hop, peck and look up; crows look about, step aside, bow and
 * call; the heron stands, stalks and strikes at a fish. All times are taste. */
#include <math.h>

#include "fowl.h"

enum { ITS_FEET_REACH = FOWL_NOWHERE, LOOKS = 0, PECKS, HOPS, CALLS, STALKS, STRIKES };

#define SPARROW_HOP_M 0.16f
#define SPARROW_APART_M 0.20f
#define CROW_HOP_M 0.32f
#define STALKS_M 0.35f
#define STALK_MPS 0.16f
#define STRIKE_REACHES_S 0.13f
#define WARY 1.9f /* times its flight distance: from there on it looks and goes aside */
#define NIGHT_BELOW (-0.07f)

static void next_of_sparrow(const Fowls *fowls, FowlFlock *flock, Fowl *bird,
                            const Terrain *terrain);
static void next_of_crow(const Fowls *fowls, FowlFlock *flock, Fowl *bird,
                         const FowlSurroundings *around);
static void next_of_heron(const Fowls *fowls, FowlFlock *flock, Fowl *bird);
static void hop_to(Fowl *bird, Vec3 to, float takes_s);

static void does_next(Fowl *bird, int32_t what, float for_s) {
    bird->does = what;
    bird->does_s = 0;
    bird->until_s = for_s;
}

void fowl_on_feet(Fowls *fowls, FowlFlock *flock, Fowl *bird,
                  const FowlSurroundings *around) {
    FowlPose *pose = &bird->now;
    const float dt_s = around->dt_s;
    const bool rests = around->sun_up < NIGHT_BELOW;
    const bool on_roost = flock->mood == FLOCK_ROOSTS;
    bird->does_s += dt_s;
    if (on_roost && bird->does != HOPS && bird->does != ITS_FEET_REACH &&
        fowls->roosts[flock->roost].tree != FOWL_NOWHERE) { /* the crown sways */
        bird->seat = fowl_seat_on(&fowls->roosts[flock->roost], bird, flock->count, around);
        pose->at = bird->seat;
    }
    if (bird->does_s >= bird->until_s) {
        pose->at = bird->seat;
        if (rests) {
            does_next(bird, LOOKS, 2.0f);
        } else if (bird->kind == FOWL_SPARROW) {
            next_of_sparrow(fowls, flock, bird, around->land.terrain);
        } else if (bird->kind == FOWL_CROW) {
            next_of_crow(fowls, flock, bird, around);
        } else {
            next_of_heron(fowls, flock, bird);
        }
    }
    const float share = clampf(bird->does_s / bird->until_s, 0, 1);
    float reaches = 0, look = 0, neck = bird->kind == FOWL_HERON ? 0.55f : 0.5f;
    if (bird->does == HOPS || bird->does == ITS_FEET_REACH) {
        const Vec3 way = vec3_sub(bird->seat, bird->hops_from);
        const float up_m = bird->does == HOPS ? 0.3f * hypotf(way.x, way.y) : 0;
        pose->at = vec3_lerp(bird->hops_from, bird->seat, share);
        pose->at.z += 4 * up_m * share * (1 - share);
    }
    if (bird->does == LOOKS) {
        look = 1.7f * (fowl_own(bird, bird->called * 64 + (uint32_t)(bird->until_s * 97)) - 0.5f);
        neck = rests ? 0 : neck;
    } else if (bird->does == PECKS) {
        reaches = share < 0.75f ? fabsf(sinf(share * 4 * PI_F)) : 0; /* three or four times */
    } else if (bird->does == CALLS) { /* it bows with each call and stretches its neck */
        const float each = share * 3 - floorf(share * 3);
        neck = 1;
        reaches = 0.35f * sinf(PI_F * fminf(each * 1.6f, 1));
    } else if (bird->does == STALKS) {
        const Vec3 way = vec3_sub(bird->seat, bird->hops_from);
        pose->at = vec3_lerp(bird->hops_from, bird->seat, share);
        pose->walks_rad += TAU_F * vec3_len(way) / bird->until_s / STALKS_M * dt_s;
        neck = 0.9f;
        reaches = 0.12f;
    } else if (bird->does == STRIKES) {
        neck = 1;
        const float back_s = bird->does_s - 2.5f * STRIKE_REACHES_S;
        reaches = back_s < 0 ? fminf(bird->does_s / STRIKE_REACHES_S, 1)
                             : fmaxf(1 - 1.6f * back_s, 0.1f);
        if (bird->does_s >= STRIKE_REACHES_S && bird->does_s < STRIKE_REACHES_S + dt_s) {
            const Vec2 ahead = { cosf(pose->heading_rad), sinf(pose->heading_rad) };
            fowls->struck++;
            fowls->struck_at = (Vec3){ pose->at.x + 0.58f * ahead.x, pose->at.y + 0.58f * ahead.y,
                                       fowls->water_m };
        }
    }
    const float quick = bird->kind == FOWL_HERON ? (bird->does == STRIKES ? 60 : 2.5f) : 25;
    pose->reaches = fowl_ease(pose->reaches, reaches, quick, dt_s);
    pose->neck = fowl_ease(pose->neck, neck, bird->kind == FOWL_HERON ? 1.5f : 12, dt_s);
    pose->look_rad = fowl_ease(pose->look_rad, look, bird->kind == FOWL_HERON ? 1.5f : 14, dt_s);
    pose->legs = fowl_ease(pose->legs, 0, 14, dt_s);
    pose->flares = fowl_ease(pose->flares, 0, 8, dt_s);
    pose->beats = fowl_ease(pose->beats, 0, 14, dt_s);
    pose->open = fowl_ease(pose->open, 0, bird->kind == FOWL_HERON ? 2.5f : 9, dt_s);
    pose->pitch_rad = fowl_ease(pose->pitch_rad, 0, 9, dt_s);
    pose->bank_rad = fowl_ease(pose->bank_rad, 0, 12, dt_s);
    bird->effort = 0;
}

static void hop_to(Fowl *bird, Vec3 to, float takes_s) {
    bird->hops_from = bird->now.at;
    bird->seat = to;
    bird->now.heading_rad +=
        remainderf(atan2f(to.y - bird->hops_from.y, to.x - bird->hops_from.x) -
                       bird->now.heading_rad, TAU_F);
    does_next(bird, HOPS, takes_s);
}

static bool is_free_of_others(const Fowls *fowls, const FowlFlock *flock, const Fowl *bird,
                              Vec3 at) {
    for (int32_t i = 0; i < flock->count; i++) {
        const Fowl *other = &fowls->all[flock->first + i];
        if (other != bird && vec3_len(vec3_sub(other->seat, at)) < SPARROW_APART_M) {
            return false;
        }
    }
    return true;
}

static void next_of_sparrow(const Fowls *fowls, FowlFlock *flock, Fowl *bird,
                            const Terrain *terrain) {
    const bool feeds = flock->mood == FLOCK_FEEDS;
    const float dice = rng_unit(&flock->rng), long_ = rng_unit(&flock->rng);
    if (feeds && dice < 0.45f) {
        does_next(bird, PECKS, 0.45f + 0.35f * long_);
        return;
    }
    if (feeds && dice < 0.80f) { /* two or three hops one after the other, and back to the others */
        const Vec3 middle = fowls->grounds[flock->ground];
        const Vec2 home = { middle.x - bird->seat.x, middle.y - bird->seat.y };
        const bool strays = vec2_len(home) > 2.0f;
        const float turn = strays ? atan2f(home.y, home.x)
                                  : bird->now.heading_rad + 2.4f * (long_ - 0.5f);
        const float far_m = SPARROW_HOP_M * (0.6f + 0.8f * rng_unit(&flock->rng));
        Vec3 to = { bird->seat.x + far_m * cosf(turn), bird->seat.y + far_m * sinf(turn), 0 };
        to.z = terrain_height(terrain, to.x, to.y);
        if (is_free_of_others(fowls, flock, bird, to)) {
            hop_to(bird, to, 0.13f);
            return;
        }
    }
    does_next(bird, LOOKS, feeds ? 0.25f + 0.5f * long_ : 0.6f + 1.8f * long_);
}

/* along the ridge, away from whoever comes near */
static bool goes_aside(const Fowls *fowls, const FowlFlock *flock, Fowl *bird, float on_m) {
    const FowlRoost *roost = &fowls->roosts[flock->roost];
    const Vec3 along = vec3_sub(roost->to, roost->from);
    const float long_m = vec3_len(along);
    if (flock->mood != FLOCK_ROOSTS || roost->kind != ROOST_RIDGE || long_m < 1) {
        return false;
    }
    const float share = vec3_dot(vec3_sub(bird->seat, roost->from), along) / (long_m * long_m);
    const float to = share + on_m / long_m;
    if (to < 0 || to > 1) {
        return false;
    }
    hop_to(bird, vec3_add(roost->from, vec3_scale(along, to)), 0.24f);
    return true;
}

/* a post or a bough is no place to walk: it hops up and comes down turned; way: -1 .. 1 */
static void turns_on_spot(Fowl *bird, float way) {
    const float turn = way * 1.8f, c = cosf(bird->now.heading_rad + turn);
    const float s = sinf(bird->now.heading_rad + turn);
    const Vec3 seat = bird->seat;
    bird->now.at = vec3_sub(seat, (Vec3){ 0.10f * c, 0.10f * s, 0 });
    hop_to(bird, seat, 0.24f);
}

static void next_of_crow(const Fowls *fowls, FowlFlock *flock, Fowl *bird,
                         const FowlSurroundings *around) {
    const float dice = rng_unit(&flock->rng), long_ = rng_unit(&flock->rng);
    const FowlRoost *roost = &fowls->roosts[flock->roost];
    const Vec3 off = vec3_sub(bird->seat, around->her);
    const bool is_wary = vec3_len(off) < WARY * FOWL_BUILD[FOWL_CROW].shy_m;
    if (dice < (is_wary ? 0.45f : 0.25f)) {
        const float away = vec3_dot(off, vec3_sub(roost->to, roost->from)) >= 0 ? 1 : -1;
        const float way = is_wary ? away : long_ < 0.5f ? -1 : 1;
        if (goes_aside(fowls, flock, bird, way * CROW_HOP_M)) {
            return;
        }
        turns_on_spot(bird, 2 * long_ - 1);
        return;
    }
    if (dice > 0.90f) {
        bird->called++;
        does_next(bird, CALLS, 1.65f);
        return;
    }
    does_next(bird, LOOKS, 0.5f + 1.6f * long_);
}

static void next_of_heron(const Fowls *fowls, FowlFlock *flock, Fowl *bird) {
    const float dice = rng_unit(&flock->rng), long_ = rng_unit(&flock->rng);
    const Vec3 home = fowls->shallows[flock->ground];
    if (bird->does == STALKS && dice < 0.55f) { /* it has seen one */
        does_next(bird, STRIKES, 1.4f);
        return;
    }
    if (dice < 0.6f) { /* along the shore: the water there is as deep */
        const int32_t next = (flock->ground + 1) % fowls->shallow_count;
        const Vec3 along = vec3_norm(vec3_sub(fowls->shallows[next], home));
        const bool is_out = vec3_dot(vec3_sub(bird->seat, home), along) > 0.5f;
        const float far_m = (is_out ? -1 : 1) * STALKS_M * (1 + long_);
        const Vec3 from = bird->now.at;
        hop_to(bird, vec3_add(bird->seat, vec3_scale(along, far_m)), fabsf(far_m) / STALK_MPS);
        bird->does = STALKS;
        bird->hops_from = from;
        return;
    }
    does_next(bird, LOOKS, 2.5f + 4 * long_);
}
