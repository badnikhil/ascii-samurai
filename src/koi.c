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
/* the start of an escape, the peak measured on carp (Spierts and van Leeuwen 1999) */
#define C_START_MPS2 54.0f
#define STRIDE_L 0.6f
#define LEAST_WAY 0.3f /* of its cruising speed: here a glide is over */
#define LEAST_BEATS_HZ 0.9f
#define SPEED_UP_PER_S 2.0f
#define GLIDE_SLOWS_PER_S 0.45f
#define BEAT_CHANGES_PER_S 5.0f
#define TURN_RADPS 1.4f
#define DASH_TURN_RADPS 10.0f /* a quarter turn in a sixth of a second; by eye */
#define TURN_CHANGES_PER_S 5.0f
#define MOST_BEND_RAD 1.1f
#define BEND_CHANGES_PER_S 7.0f
#define LEAST_FLOW_LPS 0.5f /* the bend of a turn on the spot is that of this speed */

/* where they go; all by eye */
#define SHORE_FROM 0.58f   /* of koi_shore, at the nose: here they begin to turn away */
#define SHORE_NOSE 0.90f   /* and no nose gets farther */
#define SEES_AHEAD_S 0.35f /* they turn away from where they would be then */
#define HOLDS_PER_S 6.0f   /* a nose comes nearer to an edge by so much of what is left */
#define PUSH_MPS 0.25f     /* the most that an edge moves a body that does not swim */
#define PUSH_FROM_M 0.06f
#define ROCK_ROOM_M 0.10f
#define ROCK_SEEN_M 0.45f
#define BODY_WIDE_L 0.11f /* half its breadth, as in koi.glsl */
#define CROSSES_M 0.10f   /* two that come so near pass one over the other */
#define PASSES_UNDER_M 0.15f
#define DIVES_PER_S 4.0f
#define ROUND 0.55f
#define WANDER_RAD_PER_SQRT_S 0.8f
#define WANDER_FADES_PER_S 0.25f
#define ROOM_L 1.3f /* they keep so many lengths apart */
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
#define AT_HER_IN 0.25f /* so far from the edge to the middle they gather */
#define TRUST_FROM_S 4.0f
#define TRUST_S 16.0f
#define RUNS_MPS 2.5f
#define RUN_FRIGHT_M 2.6f /* from her feet */
#define WADE_FRIGHT_M 1.2f
#define SPLASH_MPS 1.5f /* slower is what a stone does under water */
#define STONE_FRIGHT_M 2.6f
#define FRIGHT_S 0.9f
#define SHY_S 14.0f
#define FLEES_ASIDE_RAD 0.5f

#define TOUCH_UNDER_M 0.08f
#define TOUCHES_PER_S 0.35f /* of one at her feet */
#define RISES_PER_S 0.012f  /* of one that cruises */
#define STONE_RING 3.0f
#define SUNK_BELOW_M 0.15f /* over the surface: a stone that lies on the ground there */

typedef struct {  /* what a nose must not pass: the shore or a rock */
    Vec2 out;     /* unit, towards it */
    float room_m; /* until it */
} Edge;

typedef struct {
    Vec2 way;   /* where it would like to go; its length is how much */
    float pace; /* of the cruising speed */
    float under_m;
    float shuns_edge; /* how strongly it turns away from the shore */
    bool is_at_her, dives; /* dives: another swims over it */
} Wish;

static void notice(Koi *koi, const KoiAround *around, float dt_s);
static void frighten_near(Koi *koi, Vec2 from_m, float reach_m);
static Vec2 edge_near(const KoiPond *pond, Vec2 at_m);
static Wish wish_of(const Koi *koi, const KoiFish *fish, const KoiAround *around);
static Vec2 among_others(const Koi *koi, const KoiFish *fish);
static void swim(Koi *koi, KoiFish *fish, const Wish *wish, float dt_s);
static void turn_to(KoiFish *fish, Vec2 way, float most_radps, float dt_s);
static void beat_or_glide(Koi *koi, KoiFish *fish, const Wish *wish, float dt_s);
static void come_to_her(Wish *wish, const KoiFish *fish, Vec2 place_m);
static Vec2 away_from_edges(const KoiPond *pond, const KoiFish *fish, Vec2 way, float push);
static float under_the_others(const Koi *koi, const KoiFish *fish);
static float apart_m(const KoiFish *a, const KoiFish *b);
static Edge shore_at(const KoiPond *pond, Vec2 nose);
static Edge rock_at(Vec3 rock, Vec2 nose);
static void hold_back(const KoiPond *pond, KoiFish *fish, float dt_s);
static void hold_from(KoiFish *fish, Edge edge, float dt_s);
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
        fish->speed_mps = CRUISE_LPS * fish->length_m;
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
        if (koi->held >> i & 1u) {
            continue;
        }
        fish->prev = fish->now;
        const Wish wish = wish_of(koi, fish, around);
        swim(koi, fish, &wish, dt_s);
        const float often = wish.is_at_her ? TOUCHES_PER_S : RISES_PER_S;
        if (rng_unit(&koi->rng) < often * koi->liveliness * dt_s && fish->shy_s <= 0 &&
            (!wish.is_at_her || fish->now.under_m < TOUCH_UNDER_M)) {
            fish->now.under_m = fminf(fish->now.under_m, TOUCH_UNDER_M);
            koi_add_ring(koi, nose_of(fish), 1);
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
        if (bodies->impacts[i].normal_speed_mps > SPLASH_MPS && koi_shore(&koi->pond, at) < 1) {
            koi_add_ring(koi, at, STONE_RING);
            frighten_near(koi, at, STONE_FRIGHT_M);
        }
    }
    const float speed = around->has_her ? vec2_len(around->her_mps) : 0;
    const Vec2 edge = edge_near(&koi->pond, around->her_m);
    const bool is_near = around->has_her && vec2_len(vec2_sub(around->her_m, edge)) < HER_REACH_M;
    if (is_near && speed > RUNS_MPS) {
        frighten_near(koi, around->her_m, RUN_FRIGHT_M);
    } else if (is_near && speed > STANDS_MPS && koi_shore(&koi->pond, around->her_m) < 1) {
        frighten_near(koi, around->her_m, WADE_FRIGHT_M);
    }
    koi->watched_s = is_near && speed < STANDS_MPS ? koi->watched_s + dt_s : 0;
}

static void frighten_near(Koi *koi, Vec2 from_m, float reach_m) {
    for (int32_t i = 0; i < koi->count; i++) {
        if (vec2_len(vec2_sub(koi->fish[i].now.at_m, from_m)) <= reach_m) {
            koi_frighten(koi, i, from_m);
        }
    }
}

/* each in a way of its own */
void koi_frighten(Koi *koi, int32_t which, Vec2 from_m) {
    KoiFish *fish = &koi->fish[which];
    if (koi->liveliness <= 0 || fish->fright_s > 0) {
        return;
    }
    const Vec2 away = vec2_sub(fish->now.at_m, from_m);
    const float aside = rng_range(&koi->rng, -FLEES_ASIDE_RAD, FLEES_ASIDE_RAD);
    const bool is_on_it = vec2_len(away) < 1e-3f;
    const Vec2 ahead = vec2_rot((Vec2){ 1, 0 }, fish->now.heading_rad);
    fish->flees = vec2_rot(is_on_it ? ahead : vec2_norm(away), aside);
    fish->fright_s = FRIGHT_S;
    fish->shy_s = SHY_S;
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
                  lerpf(UNDER_LEAST_M, UNDER_MOST_M, unit), 9.0f, false, false };
    if (fish->shy_s > 0) {
        wish.under_m = UNDER_SHY_M;
    } else if (koi->watched_s > WATCHED_AFTER_S && koi->liveliness > 0.3f) {
        const Vec2 edge = edge_near(pond, around->her_m);
        const Vec2 before = vec2_lerp(edge, pond->middle_m, AT_HER_IN);
        const float trust = around->has_lure ? smoothf(TRUST_FROM_S, TRUST_S, koi->watched_s) : 0;
        come_to_her(&wish, fish, vec2_lerp(before, around->lure_m, trust));
        wish.shuns_edge = wish.is_at_her ? lerpf(2.0f, 0.4f, trust) : wish.shuns_edge;
    }
    wish.way = vec2_add(wish.way, among_others(koi, fish));
    if (fish->fright_s > 0) {
        wish.way = vec2_scale(fish->flees, 3);
    }
    wish.way = away_from_edges(pond, fish, wish.way, wish.shuns_edge);
    wish.under_m += UNDER_RAIN_M * smoothf(0, FULL_RAIN_MM_H, around->rain_mm_h);
    wish.pace *= koi->liveliness;
    wish.under_m = lerpf(pond->deep_m, wish.under_m, smoothf(0.05f, 0.5f, koi->liveliness));
    const float under = under_the_others(koi, fish);
    wish.dives = under > wish.under_m;
    wish.under_m = fmaxf(wish.under_m, under);
    return wish;
}

static void come_to_her(Wish *wish, const KoiFish *fish, Vec2 place_m) {
    const Vec2 own = vec2_rot((Vec2){ 1, 0 }, fish->now.heading_rad + fish->wander_rad);
    const Vec2 to = vec2_sub(place_m, nose_of(fish));
    const float far = vec2_len(to);
    wish->is_at_her = far < 2 * fish->length_m;
    wish->way = vec2_add(vec2_scale(own, 0.4f), vec2_scale(to, 1.6f / fmaxf(far, 0.5f)));
    wish->pace = wish->is_at_her ? 0.35f : 1.2f;
    wish->under_m = wish->is_at_her ? UNDER_AT_HER_M : wish->under_m;
}

/* from where it will be in a moment: along the shore, not against it, and round a rock */
static Vec2 away_from_edges(const KoiPond *pond, const KoiFish *fish, Vec2 way, float push) {
    const Vec2 ahead = vec2_rot((Vec2){ 1, 0 }, fish->now.heading_rad);
    const Vec2 there = vec2_add(nose_of(fish), vec2_scale(ahead, fish->speed_mps * SEES_AHEAD_S));
    const float close = koi_shore(pond, there) - SHORE_FROM;
    if (close > 0) {
        const Vec2 out = shore_at(pond, there).out;
        const float against = fmaxf(vec2_dot(way, out), 0) * smoothf(0, 0.25f, close);
        way = vec2_sub(way, vec2_scale(out, against + push * fminf(close, 0.5f)));
    }
    for (int32_t i = 0; i < KOI_ROCKS; i++) {
        const Edge rock = rock_at(pond->rocks[i], there);
        const float near = clampf(1 - rock.room_m / ROCK_SEEN_M, 0, 1);
        if (pond->rocks[i].z > 0 && near > 0) {
            const float against = fmaxf(vec2_dot(way, rock.out), 0) * near;
            way = vec2_sub(way, vec2_scale(rock.out, against + 2 * near));
        }
    }
    return way;
}

/* how deep it has to be to pass below those it crosses; 0: it crosses none. The first in the row
 * keeps its depth. */
static float under_the_others(const Koi *koi, const KoiFish *fish) {
    float under = 0;
    for (const KoiFish *other = koi->fish; other < fish; other++) {
        if (apart_m(fish, other) < CROSSES_M) {
            under = fmaxf(under, other->now.under_m + PASSES_UNDER_M);
        }
    }
    return under;
}

/* between the sides of two, from three places along each */
static float apart_m(const KoiFish *a, const KoiFish *b) {
    const Vec2 along_a = vec2_rot((Vec2){ 0.33f * a->length_m, 0 }, a->now.heading_rad);
    const Vec2 along_b = vec2_rot((Vec2){ 0.33f * b->length_m, 0 }, b->now.heading_rad);
    const Vec2 between = vec2_sub(a->now.at_m, b->now.at_m);
    float nearest = INFINITY;
    for (int32_t i = 0; i < 9; i++) {
        const Vec2 at_a = vec2_scale(along_a, (float)(i % 3 - 1));
        const Vec2 at_b = vec2_scale(along_b, (float)(i / 3 - 1));
        nearest = fminf(nearest, vec2_len(vec2_add(between, vec2_sub(at_a, at_b))));
    }
    return nearest - BODY_WIDE_L * (a->length_m + b->length_m);
}

/* room to the nearest ones, and a loose pull to the middle of them all */
static Vec2 among_others(const Koi *koi, const KoiFish *fish) {
    Vec2 sum = { 0, 0 }, middle = { 0, 0 };
    for (int32_t i = 0; i < koi->count; i++) {
        const Vec2 away = vec2_sub(fish->now.at_m, koi->fish[i].now.at_m);
        const float far = vec2_len(away), room = ROOM_L * fish->length_m;
        middle = vec2_add(middle, vec2_scale(koi->fish[i].now.at_m, 1 / (float)koi->count));
        if (far > 1e-4f && far < room) {
            sum = vec2_add(sum, vec2_scale(away, 2.5f * (1 / far - 1 / room) * fish->length_m));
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
    hold_back(&koi->pond, fish, dt_s);
    now->heading_rad = wrapped(now->heading_rad + fish->turn_radps * dt_s);
    const Vec2 ahead = vec2_rot((Vec2){ 1, 0 }, now->heading_rad);
    now->at_m = vec2_add(now->at_m, vec2_scale(ahead, fish->speed_mps * dt_s));
    const float shore = clampf(koi_shore(&koi->pond, now->at_m), 0, 1);
    const float ground_m = koi->pond.deep_m * (1 - 0.6f * shore * shore);
    const float under = fminf(wish->under_m, OVER_GROUND * ground_m);
    now->under_m +=
        (under - now->under_m) * (wish->dives ? DIVES_PER_S : SINKS_PER_S * (flees ? 4 : 1)) * dt_s;
}

static void turn_to(KoiFish *fish, Vec2 way, float most_radps, float dt_s) {
    KoiPose *now = &fish->now;
    const float off = wrapped(atan2f(way.y, way.x) - now->heading_rad);
    const float wanted = clampf(2.5f * off * most_radps / TURN_RADPS, -most_radps, most_radps);
    const float quick = TURN_CHANGES_PER_S * fmaxf(most_radps / TURN_RADPS, 1);
    fish->turn_radps += (wanted - fish->turn_radps) * fminf(quick * dt_s, 1);
    const float flow = fmaxf(fish->speed_mps, LEAST_FLOW_LPS * fish->length_m);
    const float bend =
        clampf(fish->turn_radps * fish->length_m / flow, -MOST_BEND_RAD, MOST_BEND_RAD);
    now->bend_rad += (bend - now->bend_rad) * fminf(BEND_CHANGES_PER_S * dt_s, 1);
}

static void beat_or_glide(Koi *koi, KoiFish *fish, const Wish *wish, float dt_s) {
    KoiPose *now = &fish->now;
    const bool flees = fish->fright_s > 0;
    const float cruise = CRUISE_LPS * fish->length_m * wish->pace;
    fish->stroke_s += fish->stroke_s > 0 ? -dt_s : dt_s;
    if (fish->stroke_s < -dt_s && fish->speed_mps < LEAST_WAY * cruise) {
        fish->stroke_s = -dt_s;
    }
    if (fabsf(fish->stroke_s) <= dt_s) { /* the other of the two */
        fish->stroke_s = fish->stroke_s > 0 ? -rng_range(&koi->rng, 0.9f, 2.6f)
                                            : rng_range(&koi->rng, 0.6f, 1.7f);
    }
    const float wanted = flees ? DASH_LPS * fish->length_m : cruise;
    const bool beats = flees || (fish->stroke_s > 0 && fish->speed_mps < 1.5f * wanted);
    if (beats) {
        const float quick = flees ? C_START_MPS2 / wanted : SPEED_UP_PER_S;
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

/* Whatever it wants, its nose stops softly before an edge: it loses the speed towards it. */
static void hold_back(const KoiPond *pond, KoiFish *fish, float dt_s) {
    hold_from(fish, shore_at(pond, nose_of(fish)), dt_s);
    for (int32_t i = 0; i < KOI_ROCKS; i++) {
        if (pond->rocks[i].z > 0) {
            hold_from(fish, rock_at(pond->rocks[i], nose_of(fish)), dt_s);
        }
    }
}

static void hold_from(KoiFish *fish, Edge edge, float dt_s) {
    const Vec2 ahead = vec2_rot((Vec2){ 1, 0 }, fish->now.heading_rad);
    const float swims = vec2_dot(ahead, edge.out);
    const float turns = 0.5f * fish->length_m * vec2_dot((Vec2){ -ahead.y, ahead.x }, edge.out);
    float too_quick = fmaxf(fish->speed_mps * swims, 0) + fmaxf(fish->turn_radps * turns, 0) -
                      HOLDS_PER_S * fmaxf(edge.room_m, 0);
    if (too_quick > 0 && swims > 0.05f) {
        const float less = fminf(too_quick / swims, fish->speed_mps);
        fish->speed_mps -= less;
        too_quick -= less * swims;
    }
    if (too_quick > 0 && fish->turn_radps * turns > 0) {
        fish->turn_radps *= fmaxf(1 - too_quick / (fish->turn_radps * turns), 0);
    }
    const float push = PUSH_MPS * (1 - smoothf(0, PUSH_FROM_M, edge.room_m));
    fish->now.at_m = vec2_sub(fish->now.at_m, vec2_scale(edge.out, push * dt_s));
}

static Edge shore_at(const KoiPond *pond, Vec2 nose) {
    const float step_m = 0.02f, shore = koi_shore(pond, nose);
    const Vec2 rises = { (koi_shore(pond, (Vec2){ nose.x + step_m, nose.y }) - shore) / step_m,
                         (koi_shore(pond, (Vec2){ nose.x, nose.y + step_m }) - shore) / step_m };
    const float steep = fmaxf(vec2_len(rises), 0.05f);
    return (Edge){ vec2_scale(rises, 1 / steep), (SHORE_NOSE - shore) / steep };
}

static Edge rock_at(Vec3 rock, Vec2 nose) {
    const Vec2 to = vec2_sub((Vec2){ rock.x, rock.y }, nose);
    const float far = fmaxf(vec2_len(to), 0.01f);
    return (Edge){ vec2_scale(to, 1 / far), far - rock.z - ROCK_ROOM_M };
}

void koi_add_ring(Koi *koi, Vec2 at_m, float strength) {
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
