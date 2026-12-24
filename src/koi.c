#include "koi.h"

#include <math.h>
#include <string.h>

#include "fnv.h"

/* Sizes and numbers as in the task; what has no source is marked "by eye". */
#define FEWEST 5
#define SHORTEST_M 0.40f
#define LONGEST_M 0.70f

/* They stop feeding below some 10 C and hardly move at 4 (advice for keepers of koi). */
#define COLD_C 4.0f
#define WARM_C 16.0f
#define ASLEEP 0.10f /* of a warm day's liveliness, by night */
#define DUSK_SUN_Z -0.05f
#define DAY_SUN_Z 0.10f

/* Swimming, in body lengths: a carp goes some 0.6 of its length with each beat of the tail. Koi
 * beat a few times and glide (Wu, Yang and Zeng 2007, burst-and-coast). */
#define CRUISE_LPS 0.75f
#define DASH_LPS 4.0f
#define STRIDE_L 0.6f
#define LEAST_BEATS_HZ 0.9f
#define SPEED_UP_PER_S 2.0f
#define GLIDE_SLOWS_PER_S 0.45f
#define BEAT_CHANGES_PER_S 5.0f
#define TURN_RADPS 1.4f
#define DASH_TURN_RADPS 14.0f /* a half turn in a quarter of a second */
#define TURN_CHANGES_PER_S 5.0f
#define MOST_BEND_RAD 1.1f
#define BEND_CHANGES_PER_S 7.0f
#define LEAST_FLOW_LPS 0.5f /* the bend of a turn on the spot is that of this speed */

/* where they go; all by eye */
#define SHORE_FROM 0.58f /* of koi_shore, at the nose: here they begin to turn away */
#define SHORE_NOSE 0.90f /* and no nose gets farther */
#define ROUND 0.55f
#define WANDER_RAD_PER_SQRT_S 0.8f
#define WANDER_FADES_PER_S 0.25f
#define ROOM_L 0.9f /* they keep so many lengths apart */
#define FLOCK 0.12f
#define UNDER_LEAST_M 0.10f
#define UNDER_MOST_M 0.32f
#define UNDER_SHY_M 0.45f
#define UNDER_AT_HER_M 0.05f
#define UNDER_RAIN_M 0.10f /* so much deeper in the rain */
#define FULL_RAIN_MM_H 2.0f
#define SINKS_PER_S 0.6f
#define OVER_GROUND 0.8f /* of the depth, at most */

#define HER_REACH_M 1.6f /* she stands at the edge when it is so near */
#define STANDS_MPS 0.15f
#define WATCHED_AFTER_S 2.0f
#define RUNS_MPS 2.5f
#define RUN_FRIGHT_M 2.6f /* from her feet */
#define WADE_FRIGHT_M 1.2f
#define STONE_FRIGHT_M 2.6f
#define FRIGHT_S 0.9f
#define SHY_S 14.0f
#define FLEES_ASIDE_RAD 0.5f

#define TOUCH_UNDER_M 0.08f
#define TOUCHES_PER_S 0.35f /* of one at her feet */
#define RISES_PER_S 0.012f  /* of one that cruises */
#define STONE_RING 3.0f
#define SUNK_BELOW_M 0.15f /* over the surface: a stone that lies on the ground there */

typedef struct {
    Vec2 way;    /* where it would like to go; its length is how much */
    float pace;  /* of the cruising speed */
    float under_m;
    bool is_at_her;
} Wish;

static void notice(Koi *koi, const KoiAround *around, float dt_s);
static void frighten(Koi *koi, Vec2 from_m, float reach_m);
static Vec2 edge_near(const KoiPond *pond, Vec2 at_m);
static Wish wish_of(const Koi *koi, const KoiFish *fish, const KoiAround *around);
static Vec2 among_others(const Koi *koi, const KoiFish *fish);
static void swim(Koi *koi, KoiFish *fish, const Wish *wish, float dt_s);
static void turn_to(KoiFish *fish, Vec2 way, float most_radps, float dt_s);
static void beat_or_glide(Koi *koi, KoiFish *fish, const Wish *wish, float dt_s);
static void stay_in(const KoiPond *pond, KoiFish *fish);
static void add_ring(Koi *koi, Vec2 at_m, float strength);
static Vec2 nose_of(const KoiFish *fish);
static float wrapped(float rad);

void koi_init(Koi *koi, uint32_t seed) {
    memset(koi, 0, sizeof *koi);
    rng_seed(&koi->rng, seed);
    for (int32_t i = 0; i < KOI_RINGS; i++) {
        koi->rings[i].age_s = KOI_RING_LASTS_S;
    }
}

void koi_live_in(Koi *koi, KoiPond pond) {
    koi->pond = pond;
    koi->count = FEWEST + (int32_t)rng_range(&koi->rng, 0, KOI_MAX - FEWEST + 1);
    for (int32_t i = 0; i < koi->count; i++) {
        const float turn = 2 * PI_F * ((float)i + rng_unit(&koi->rng)) / (float)koi->count;
        const float out = rng_range(&koi->rng, 0.2f, 0.5f);
        KoiFish *fish = &koi->fish[i];
        *fish = (KoiFish){ .length_m = rng_range(&koi->rng, SHORTEST_M, LONGEST_M),
                           .looks = rng_u32(&koi->rng) };
        fish->now = (KoiPose){ .at_m = { pond.middle_m.x + out * pond.half_m.x * cosf(turn),
                                         pond.middle_m.y + out * pond.half_m.y * sinf(turn) },
                               .under_m = UNDER_MOST_M,
                               .heading_rad = wrapped(turn + PI_F / 2),
                               .beat_rad = rng_range(&koi->rng, 0, 2 * PI_F) };
        fish->prev = fish->now;
    }
}

void koi_step(Koi *koi, const KoiAround *around, float dt_s) {
    if (koi->count == 0) {
        return;
    }
    koi->liveliness = koi_liveliness(around->water_c, around->sky);
    for (int32_t i = 0; i < KOI_RINGS; i++) {
        koi->rings[i].age_s = fminf(koi->rings[i].age_s + dt_s, KOI_RING_LASTS_S);
    }
    notice(koi, around, dt_s);
    for (int32_t i = 0; i < koi->count; i++) {
        KoiFish *fish = &koi->fish[i];
        fish->prev = fish->now;
        const Wish wish = wish_of(koi, fish, around);
        swim(koi, fish, &wish, dt_s);
        const float often = wish.is_at_her ? TOUCHES_PER_S : RISES_PER_S;
        if (rng_unit(&koi->rng) < often * koi->liveliness * dt_s && fish->shy_s <= 0 &&
            (!wish.is_at_her || fish->now.under_m < TOUCH_UNDER_M)) {
            fish->now.under_m = fminf(fish->now.under_m, TOUCH_UNDER_M);
            add_ring(koi, nose_of(fish), 1);
        }
    }
}

float koi_liveliness(float water_c, const SkyLight *sky) {
    const float day = smoothf(DUSK_SUN_Z, DAY_SUN_Z, sky->sun_dir.z);
    return smoothf(COLD_C, WARM_C, water_c) * lerpf(ASLEEP, 1, day);
}

float koi_shore(const KoiPond *pond, Vec2 at_m) {
    const Vec2 at = { (at_m.x - pond->middle_m.x) / pond->half_m.x,
                      (at_m.y - pond->middle_m.y) / pond->half_m.y };
    const float turn = atan2f(at.y, at.x);
    return vec2_len(at) + 0.07f * sinf(3 * turn + 1) + 0.04f * sinf(5 * turn);
}

bool koi_covers(const KoiPond *pond, Vec3 at_m) {
    return pond->half_m.x > 0 && at_m.z < pond->surface_m + SUNK_BELOW_M &&
           koi_shore(pond, (Vec2){ at_m.x, at_m.y }) < 1;
}

static void notice(Koi *koi, const KoiAround *around, float dt_s) {
    const Bodies *bodies = around->bodies;
    for (int32_t i = 0; i < bodies->impact_count; i++) {
        const Vec2 at = { bodies->impacts[i].pos.x, bodies->impacts[i].pos.y };
        if (koi_shore(&koi->pond, at) < 1) {
            add_ring(koi, at, STONE_RING);
            frighten(koi, at, STONE_FRIGHT_M);
        }
    }
    const float speed = around->has_her ? vec2_len(around->her_mps) : 0;
    const Vec2 edge = edge_near(&koi->pond, around->her_m);
    const bool is_near =
        around->has_her && vec2_len(vec2_sub(around->her_m, edge)) < HER_REACH_M;
    if (is_near && speed > RUNS_MPS) {
        frighten(koi, around->her_m, RUN_FRIGHT_M);
    } else if (is_near && speed > STANDS_MPS && koi_shore(&koi->pond, around->her_m) < 1) {
        frighten(koi, around->her_m, WADE_FRIGHT_M);
    }
    koi->watched_s = is_near && speed < STANDS_MPS ? koi->watched_s + dt_s : 0;
}

/* The nearer ones only, each in a way of its own; one that flees already is not startled again. */
static void frighten(Koi *koi, Vec2 from_m, float reach_m) {
    if (koi->liveliness <= 0) {
        return;
    }
    for (int32_t i = 0; i < koi->count; i++) {
        KoiFish *fish = &koi->fish[i];
        const Vec2 away = vec2_sub(fish->now.at_m, from_m);
        if (fish->fright_s > 0 || vec2_len(away) > reach_m) {
            continue;
        }
        const float aside = rng_range(&koi->rng, -FLEES_ASIDE_RAD, FLEES_ASIDE_RAD);
        const bool is_on_it = vec2_len(away) < 1e-3f;
        const Vec2 ahead = vec2_rot((Vec2){ 1, 0 }, fish->now.heading_rad);
        fish->flees = vec2_rot(is_on_it ? ahead : vec2_norm(away), aside);
        fish->fright_s = FRIGHT_S;
        fish->shy_s = SHY_S;
    }
}

/* the point of the pond nearest to a place, near enough: straight towards the middle */
static Vec2 edge_near(const KoiPond *pond, Vec2 at_m) {
    return vec2_lerp(pond->middle_m, at_m, 1 / fmaxf(koi_shore(pond, at_m), 1));
}

static Wish wish_of(const Koi *koi, const KoiFish *fish, const KoiAround *around) {
    const KoiPond *pond = &koi->pond;
    const Vec2 out = vec2_sub(fish->now.at_m, pond->middle_m);
    const Vec2 round = vec2_norm((Vec2){ -out.y / pond->half_m.y, out.x / pond->half_m.x });
    const Vec2 own = vec2_rot((Vec2){ 1, 0 }, fish->now.heading_rad + fish->wander_rad);
    const float unit = unit_from_u32(hash_u32(fish->looks));
    Wish wish = { vec2_add(own, vec2_scale(round, ROUND)), 0.75f + 0.5f * unit,
                  lerpf(UNDER_LEAST_M, UNDER_MOST_M, unit), false };
    if (fish->shy_s > 0) {
        wish.under_m = UNDER_SHY_M;
    } else if (koi->watched_s > WATCHED_AFTER_S && koi->liveliness > 0.3f) {
        const Vec2 edge = edge_near(pond, around->her_m);
        const Vec2 to = vec2_sub(vec2_lerp(edge, pond->middle_m, 0.25f), nose_of(fish));
        const float far = vec2_len(to);
        wish.is_at_her = far < 2 * fish->length_m;
        wish.way = vec2_add(vec2_scale(own, 0.4f), vec2_scale(to, 1.6f / fmaxf(far, 0.5f)));
        wish.pace = wish.is_at_her ? 0.35f : 1.2f;
        wish.under_m = wish.is_at_her ? UNDER_AT_HER_M : wish.under_m;
    }
    wish.way = vec2_add(wish.way, among_others(koi, fish));
    if (fish->fright_s > 0) {
        wish.way = vec2_scale(fish->flees, 3);
    }
    const float close = koi_shore(pond, nose_of(fish)) - SHORE_FROM;
    if (close > 0) {
        const Vec2 in = vec2_norm((Vec2){ -out.x / (pond->half_m.x * pond->half_m.x),
                                          -out.y / (pond->half_m.y * pond->half_m.y) });
        const float push = wish.is_at_her ? 2.0f : 9.0f;
        wish.way = vec2_add(wish.way, vec2_scale(in, push * close));
    }
    wish.under_m += UNDER_RAIN_M * smoothf(0, FULL_RAIN_MM_H, around->rain_mm_h);
    wish.pace *= koi->liveliness;
    wish.under_m = lerpf(pond->deep_m, wish.under_m, smoothf(0.05f, 0.5f, koi->liveliness));
    return wish;
}

/* room to the nearest ones, and a loose pull to the middle of them all */
static Vec2 among_others(const Koi *koi, const KoiFish *fish) {
    Vec2 sum = { 0, 0 }, middle = { 0, 0 };
    for (int32_t i = 0; i < koi->count; i++) {
        const Vec2 away = vec2_sub(fish->now.at_m, koi->fish[i].now.at_m);
        const float far = vec2_len(away), room = ROOM_L * fish->length_m;
        middle = vec2_add(middle, vec2_scale(koi->fish[i].now.at_m, 1 / (float)koi->count));
        if (far > 1e-4f && far < room) {
            sum = vec2_add(sum, vec2_scale(away, 1.5f * (1 / far - 1 / room) * fish->length_m));
        }
    }
    return vec2_add(sum, vec2_scale(vec2_sub(middle, fish->now.at_m), FLOCK));
}

static void swim(Koi *koi, KoiFish *fish, const Wish *wish, float dt_s) {
    KoiPose *now = &fish->now;
    const bool flees = fish->fright_s > 0;
    fish->fright_s = fmaxf(fish->fright_s - dt_s, 0);
    fish->shy_s = fmaxf(fish->shy_s - dt_s, 0);
    fish->wander_rad += rng_range(&koi->rng, -1, 1) * WANDER_RAD_PER_SQRT_S * sqrtf(3 * dt_s) -
                        fish->wander_rad * WANDER_FADES_PER_S * dt_s;
    const float slow = 0.15f + 0.85f * koi->liveliness;
    turn_to(fish, wish->way, flees ? DASH_TURN_RADPS : TURN_RADPS * slow, dt_s);
    beat_or_glide(koi, fish, wish, dt_s);
    const Vec2 ahead = vec2_rot((Vec2){ 1, 0 }, now->heading_rad);
    now->at_m = vec2_add(now->at_m, vec2_scale(ahead, fish->speed_mps * dt_s));
    stay_in(&koi->pond, fish);
    const float shore = clampf(koi_shore(&koi->pond, now->at_m), 0, 1);
    const float ground_m = koi->pond.deep_m * (1 - 0.6f * shore * shore);
    const float under = fminf(wish->under_m, OVER_GROUND * ground_m);
    now->under_m += (under - now->under_m) * SINKS_PER_S * (flees ? 4 : 1) * dt_s;
}

static void turn_to(KoiFish *fish, Vec2 way, float most_radps, float dt_s) {
    KoiPose *now = &fish->now;
    const float off = wrapped(atan2f(way.y, way.x) - now->heading_rad);
    const float wanted = clampf(2.5f * off * most_radps / TURN_RADPS, -most_radps, most_radps);
    const float quick = TURN_CHANGES_PER_S * fmaxf(most_radps / TURN_RADPS, 1);
    fish->turn_radps += (wanted - fish->turn_radps) * fminf(quick * dt_s, 1);
    now->heading_rad = wrapped(now->heading_rad + fish->turn_radps * dt_s);
    const float flow = fmaxf(fish->speed_mps, LEAST_FLOW_LPS * fish->length_m);
    const float bend =
        clampf(fish->turn_radps * fish->length_m / flow, -MOST_BEND_RAD, MOST_BEND_RAD);
    now->bend_rad += (bend - now->bend_rad) * fminf(BEND_CHANGES_PER_S * dt_s, 1);
}

static void beat_or_glide(Koi *koi, KoiFish *fish, const Wish *wish, float dt_s) {
    KoiPose *now = &fish->now;
    fish->stroke_s += fish->stroke_s > 0 ? -dt_s : dt_s;
    if (fabsf(fish->stroke_s) <= dt_s) { /* the other of the two */
        fish->stroke_s = fish->stroke_s > 0 ? -rng_range(&koi->rng, 0.7f, 2.2f)
                                            : rng_range(&koi->rng, 0.9f, 2.4f);
    }
    const bool flees = fish->fright_s > 0;
    const float cruise = CRUISE_LPS * fish->length_m * wish->pace;
    const float wanted = flees ? DASH_LPS * fish->length_m : cruise;
    const bool beats = flees || (fish->stroke_s > 0 && fish->speed_mps < 1.5f * wanted);
    if (beats) {
        const float quick = flees ? 5 * SPEED_UP_PER_S : SPEED_UP_PER_S;
        fish->speed_mps += (wanted * (flees ? 1.0f : 1.25f) - fish->speed_mps) * quick * dt_s;
    } else { /* water takes the more the faster it goes */
        const float lps = fish->speed_mps / fish->length_m;
        fish->speed_mps -= fish->speed_mps * GLIDE_SLOWS_PER_S * (1 + lps) * dt_s;
    }
    const float share = beats ? (flees ? 1.5f : fminf(0.35f + koi->liveliness, 1)) : 0;
    now->beat_share += (share - now->beat_share) * fminf(BEAT_CHANGES_PER_S * dt_s, 1);
    const float hz = fmaxf(fish->speed_mps / (STRIDE_L * fish->length_m),
                           LEAST_BEATS_HZ * (0.3f + 0.7f * koi->liveliness));
    if (now->beat_rad > 2 * PI_F) {
        now->beat_rad -= 2 * PI_F;
        fish->prev.beat_rad -= 2 * PI_F;
    }
    now->beat_rad += 2 * PI_F * hz * dt_s;
}

/* the nose slides along the shore */
static void stay_in(const KoiPond *pond, KoiFish *fish) {
    const Vec2 nose = nose_of(fish);
    const float shore = koi_shore(pond, nose);
    if (shore > SHORE_NOSE) {
        const Vec2 back = vec2_scale(vec2_sub(pond->middle_m, nose), 1 - SHORE_NOSE / shore);
        fish->now.at_m = vec2_add(fish->now.at_m, back);
    }
}

static void add_ring(Koi *koi, Vec2 at_m, float strength) {
    koi->rings[koi->rung++ % KOI_RINGS] = (KoiRing){ at_m, 0, strength };
}

static Vec2 nose_of(const KoiFish *fish) {
    const Vec2 ahead = vec2_rot((Vec2){ 1, 0 }, fish->now.heading_rad);
    return vec2_add(fish->now.at_m, vec2_scale(ahead, fish->length_m / 2));
}

KoiPose koi_pose_at(const KoiFish *fish, float alpha) {
    const KoiPose *a = &fish->prev, *b = &fish->now;
    return (KoiPose){ vec2_lerp(a->at_m, b->at_m, alpha),
                      lerpf(a->under_m, b->under_m, alpha),
                      a->heading_rad + alpha * wrapped(b->heading_rad - a->heading_rad),
                      lerpf(a->bend_rad, b->bend_rad, alpha),
                      lerpf(a->beat_rad, b->beat_rad, alpha),
                      lerpf(a->beat_share, b->beat_share, alpha) };
}

static float wrapped(float rad) {
    return remainderf(rad, 2 * PI_F);
}

uint32_t koi_hash(const Koi *koi) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &koi->rng.state, sizeof koi->rng.state);
    hash = fnv1a_bytes(hash, &koi->pond, sizeof koi->pond); /* floats alone: no padding */
    hash = fnv1a_bytes(hash, &koi->count, sizeof koi->count);
    hash = fnv1a_bytes(hash, koi->fish, (size_t)koi->count * sizeof koi->fish[0]);
    hash = fnv1a_bytes(hash, koi->rings, sizeof koi->rings);
    hash = fnv1a_bytes(hash, &koi->rung, sizeof koi->rung);
    return fnv1a_bytes(hash, &koi->watched_s, sizeof koi->watched_s);
}
