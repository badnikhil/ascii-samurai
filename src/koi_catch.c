#include "koi_catch.h"

#include <math.h>
#include <string.h>

#include "fnv.h"
#include "physics_constants.h"

/* What starts it. A steady hand of 0.2 m/s may touch it, one of 1 m/s may not come within 0.2 m.
 * By eye; that it is speed and nearness is how the organ in its side feels water. */
#define FELT_MPS 0.30f
#define FELT_REACH_M 0.15f
#define SEEN_MPS 0.90f /* a hand over the water */
#define SEEN_REACH_M 0.25f
#define SHADOW_MPS 0.65f /* that of her head on the water */
#define SHADOW_REACH_M 0.32f
#define SUN_LEAST_Z 0.08f
#define STEP_FELT_S 0.45f /* a foot that comes down is felt so far for each m/s of hers */
/* Nerves: 25 ms, and 10 ms for the muscles (goldfish, Preuss et al. 2006 as given in later papers).
 * The eye's way is some 20 ms longer. Then it bends before it goes: by eye, for so large a fish. */
#define NERVES_S 0.035f
#define EYE_S 0.020f
#define BENDS_S 0.050f

/* The hand closes on what lies in it. */
#define GRASP_M 0.075f /* from the middle of the palm to the side of the fish */
#define GRASP_BEST_L 0.15f /* it is held best behind the gills, so far before its middle */
#define GRASP_ALONG_L 0.32f /* and from there on so far each way */
/* Two sides of the fingers press with so much, and slime has little friction; by eye. */
#define PRESS_N 38.0f
#define SLIME_FRICTION 0.15f
/* It beats with this acceleration of its own mass, less as it tires. Peak accelerations of a
 * start are far higher (54), but against water, not in air. By eye. */
#define PULL_LEAST_MPS2 3.0f
#define PULL_MOST_MPS2 12.0f
#define TIRES_S 9.0f
#define BEATS_S 0.42f
#define BEATS_HZ 7.0f
#define RESTS_LEAST_S 0.45f
#define RESTS_MOST_S 1.5f
#define TURNS_IN_HAND_PER_S 4.0f
#define LIES_OVER_PALM_M 0.030f
#define SLIPS_UP_MPS 1.1f
#define SLIPS_OUT_MPS 0.7f
#define FALL_FRIGHT_M 1.6f /* of the hardest */
#define HARD_FALL_MPS 3.0f
#define OPENS_OVER_M 0.13f /* its middle over the water: so low she bends to let it go */
#define SLIDES_MPS 0.55f
#define SOFT_FALL_MPS 1.7f /* nobody is startled by less */

#define DRIPS_PER_S 14.0f
#define DRIES_S 1.6f
#define DROP_LEAST_M 0.007f
#define DROP_MOST_M 0.017f
#define DROPS_FROM_M 0.07f
#define DROPS_RING 0.35f
#define DROP_AIR_PER_S 0.6f

static void notice(KoiCatch *hand, Koi *koi, const CatchAround *around, float dt_s);
static void notice_steps(KoiCatch *hand, Koi *koi, const CatchAround *around);
static void startle(KoiCatch *hand, const Koi *koi, int32_t which, Vec2 by_m, float nerves_s);
static float far_from_body(const Koi *koi, const KoiFish *fish, Vec3 at);
static bool shadow_on_water(const Koi *koi, const SkyLight *sky, Vec3 of, Vec2 *out_at);
static void hand_and_water(KoiCatch *hand, Koi *koi, const CatchAround *around, float dt_s);
static void close_on(KoiCatch *hand, Koi *koi, const HeroKneel *kneel);
static void lie_in_hand(KoiCatch *hand, Koi *koi, const CatchAround *around, float dt_s);
static void beat(KoiCatch *hand, const KoiFish *fish, float both, float dt_s);
static void fall(KoiCatch *hand, Koi *koi, float dt_s);
static void show(const KoiCatch *hand, Koi *koi, float dt_s);
static void splash(KoiCatch *hand, Vec3 at, int32_t count, float mps);
static void step_drops(KoiCatch *hand, Koi *koi, float dt_s);
static void tell(KoiCatch *hand, CatchEventKind kind, Vec3 at, float hard);

void koi_catch_init(KoiCatch *hand, uint32_t seed) {
    memset(hand, 0, sizeof *hand);
    rng_seed(&hand->rng, seed);
}

/* A carp of 50 cm has some 1.9 kg (Fulton's factor 1.5). */
float koi_mass_kg(float length_m) {
    return 15.0f * length_m * length_m * length_m;
}

static float stir(float speed_mps, float far_m, float reach_m) {
    return speed_mps / (1 + far_m * far_m / (reach_m * reach_m));
}

float koi_stir_felt(float speed_mps, float far_m) {
    return stir(speed_mps, far_m, FELT_REACH_M) / FELT_MPS;
}

void koi_catch_step(KoiCatch *hand, Koi *koi, const CatchAround *around, float dt_s) {
    if (koi->count == 0) {
        return;
    }
    const HeroKneel *kneel = around->kneel;
    notice_steps(hand, koi, around);
    for (int32_t i = 0; i < koi->count; i++) {
        if (hand->startle_s[i] > 0) {
            hand->startle_s[i] -= dt_s;
            if (hand->startle_s[i] <= 0) {
                koi_frighten(koi, i, hand->startled_by[i]);
            }
        }
    }
    if (kneel->state >= KNEEL_DOWN && kneel->down > 0) {
        notice(hand, koi, around, dt_s);
        hand_and_water(hand, koi, around, dt_s);
        if (hand->hold == CATCH_NONE && hero_kneel_closed(kneel, dt_s)) {
            close_on(hand, koi, kneel);
        }
        hand->has_prev = true;
    } else {
        hand->has_prev = false;
    }
    hand->prev_head = around->gait->body.joint[JOINT_HEAD];
    hand->prev_at = hand->at;
    hand->prev_nose = hand->nose;
    if (hand->hold == CATCH_IN_HAND) {
        lie_in_hand(hand, koi, around, dt_s);
    } else if (hand->hold == CATCH_FALLS) {
        fall(hand, koi, dt_s);
    }
    koi->held = hand->hold == CATCH_NONE ? 0 : 1u << hand->which;
    if (koi->held) {
        show(hand, koi, dt_s);
    }
    step_drops(hand, koi, dt_s);
}

/* the hand and the shadows of head and hand */
static void notice(KoiCatch *hand, Koi *koi, const CatchAround *around, float dt_s) {
    const HeroKneel *kneel = around->kneel;
    if (!hand->has_prev || koi->liveliness <= 0) {
        return;
    }
    const Vec3 palm = kneel->palm[SIDE_RIGHT], head = around->gait->body.joint[JOINT_HEAD];
    const float palm_mps = vec3_len(hero_kneel_palm_mps(kneel, dt_s));
    const bool in_water = palm.z < koi->pond.surface_m;
    Vec2 shade = { 0, 0 }, shade_was = { 0, 0 };
    const bool has_shade = shadow_on_water(koi, around->sky, head, &shade) &&
                           shadow_on_water(koi, around->sky, hand->prev_head, &shade_was);
    const float shade_mps = has_shade ? vec2_len(vec2_sub(shade, shade_was)) / dt_s : 0;
    for (int32_t i = 0; i < koi->count; i++) {
        const KoiFish *fish = &koi->fish[i];
        const float far_m = far_from_body(koi, fish, palm);
        const float by_hand = in_water
                                  ? koi_stir_felt(palm_mps, far_m)
                                  : stir(palm_mps, far_m, SEEN_REACH_M) / SEEN_MPS;
        const Vec3 on_fish = { shade.x, shade.y, koi->pond.surface_m - fish->now.under_m };
        const float by_shade =
            has_shade ? stir(shade_mps, far_from_body(koi, fish, on_fish), SHADOW_REACH_M) /
                            SHADOW_MPS
                      : 0;
        if (by_hand > 1) {
            startle(hand, koi, i, (Vec2){ palm.x, palm.y }, NERVES_S + (in_water ? 0 : EYE_S));
        } else if (by_shade > 1) {
            startle(hand, koi, i, shade, NERVES_S + EYE_S);
        }
    }
}

static void notice_steps(KoiCatch *hand, Koi *koi, const CatchAround *around) {
    const float reach_m = STEP_FELT_S * vec2_len(around->her_mps);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Foot *foot = &around->gait->foot[side];
        const bool lands = foot->planted && !hand->stood[side];
        hand->stood[side] = foot->planted;
        for (int32_t i = 0; i < koi->count && lands && koi->liveliness > 0; i++) {
            if (far_from_body(koi, &koi->fish[i], foot->sole) < reach_m) {
                startle(hand, koi, i, (Vec2){ foot->sole.x, foot->sole.y }, NERVES_S);
            }
        }
    }
}

static void startle(KoiCatch *hand, const Koi *koi, int32_t which, Vec2 by_m, float nerves_s) {
    if (hand->startle_s[which] > 0 || koi->fish[which].fright_s > 0 || koi->held >> which & 1u) {
        return;
    }
    hand->startle_s[which] = nerves_s + BENDS_S;
    hand->startled_by[which] = by_m;
}

/* the place on the line from tail to nose nearest to `at`, in metres towards the nose */
static float along_body(const KoiFish *fish, Vec3 at) {
    const Vec2 off = vec2_sub((Vec2){ at.x, at.y }, fish->now.at_m);
    const Vec2 ahead = vec2_rot((Vec2){ 1, 0 }, fish->now.heading_rad);
    return clampf(vec2_dot(off, ahead), -0.5f * fish->length_m, 0.5f * fish->length_m);
}

/* from that line */
static float far_from_body(const Koi *koi, const KoiFish *fish, Vec3 at) {
    const float along_m = along_body(fish, at);
    const Vec2 ahead = vec2_rot((Vec2){ along_m, 0 }, fish->now.heading_rad);
    const Vec3 on_it = { fish->now.at_m.x + ahead.x, fish->now.at_m.y + ahead.y,
                         koi->pond.surface_m - fish->now.under_m };
    return vec3_len(vec3_sub(at, on_it));
}

static bool shadow_on_water(const Koi *koi, const SkyLight *sky, Vec3 of, Vec2 *out_at) {
    const Vec3 sun = sky->sun_dir;
    if (sun.z < SUN_LEAST_Z || sky_light_disc_seen(sky) < 0.3f) {
        return false;
    }
    const float back = (of.z - koi->pond.surface_m) / sun.z;
    *out_at = (Vec2){ of.x - sun.x * back, of.y - sun.y * back };
    return true;
}

static void hand_and_water(KoiCatch *hand, Koi *koi, const CatchAround *around, float dt_s) {
    const Vec3 palm = around->kneel->palm[SIDE_RIGHT];
    const Vec2 at = { palm.x, palm.y };
    const float mps = vec3_len(hero_kneel_palm_mps(around->kneel, dt_s));
    const bool in_water = palm.z < koi->pond.surface_m && koi_shore(&koi->pond, at) < 1;
    if (in_water != hand->was_in_water && hand->has_prev) {
        const Vec3 there = { palm.x, palm.y, koi->pond.surface_m };
        koi_add_ring(koi, at, 0.5f + clampf(mps, 0, 1.5f));
        splash(hand, there, (int32_t)clampf(9 * (mps - 0.45f), 0, 9), 0.9f * mps);
        tell(hand, CATCH_HAND_IN, there, clampf(mps, 0.1f, 1));
    } else if (in_water && rng_unit(&hand->rng) < 2.2f * clampf(mps - 0.06f, 0, 1) * dt_s * 4) {
        koi_add_ring(koi, at, 0.45f); /* it draws the surface along */
    }
    hand->was_in_water = in_water;
    hand->wet = in_water ? 1 : hand->wet * expf(-dt_s / DRIES_S);
    if (!in_water && rng_unit(&hand->rng) < DRIPS_PER_S * hand->wet * hand->wet * dt_s) {
        splash(hand, vec3_sub(palm, (Vec3){ 0, 0, 0.03f }), 1, 0.08f);
    }
}

static void close_on(KoiCatch *hand, Koi *koi, const HeroKneel *kneel) {
    const Vec3 palm = kneel->palm[SIDE_RIGHT];
    float best = 0;
    for (int32_t i = 0; i < koi->count; i++) {
        const KoiFish *fish = &koi->fish[i];
        const float side_m = far_from_body(koi, fish, palm) - 0.08f * fish->length_m;
        const float along_m = along_body(fish, palm);
        const float off = fabsf(along_m - GRASP_BEST_L * fish->length_m) /
                          (GRASP_ALONG_L * fish->length_m);
        const float fits = (1 - fmaxf(side_m, 0) / GRASP_M) * (1 - off * off);
        if (side_m < GRASP_M && off < 1 && fits > best) {
            best = fits;
            hand->which = i;
            hand->along_m = along_m;
        }
    }
    if (best <= 0) {
        tell(hand, CATCH_CLOSED, palm, 0.5f);
        return;
    }
    const KoiFish *fish = &koi->fish[hand->which];
    const KoiPose pose = fish->now;
    hand->hold = CATCH_IN_HAND;
    hand->fits = best;
    hand->held_s = 0;
    hand->startle_s[hand->which] = 0;
    hand->at = hand->prev_at =
        (Vec3){ pose.at_m.x, pose.at_m.y, koi->pond.surface_m - pose.under_m };
    hand->nose = hand->prev_nose = (Vec3){ cosf(pose.heading_rad), sinf(pose.heading_rad), 0 };
    hand->rests_s = 0.10f; /* it does not wait */
    hand->beats_s = 0;
    koi_add_ring(koi, pose.at_m, 2);
    splash(hand, (Vec3){ pose.at_m.x, pose.at_m.y, koi->pond.surface_m }, 26, 1.35f);
    tell(hand, CATCH_CAUGHT, palm, best);
}

/* Its middle comes to lie over the hand, or over the two, and across her. */
static void lie_in_hand(KoiCatch *hand, Koi *koi, const CatchAround *around, float dt_s) {
    const HeroKneel *kneel = around->kneel;
    KoiFish *fish = &koi->fish[hand->which];
    hand->held_s += dt_s;
    const float both = smoothf(0, 1, kneel->both);
    const Vec3 left = { -sinf(kneel->faces_rad), cosf(kneel->faces_rad), 0 };
    const float to_left = vec3_dot(hand->nose, left) < 0 ? -1.0f : 1.0f;
    const Vec3 across = vec3_scale(left, to_left);
    hand->nose = vec3_norm(
        vec3_lerp(hand->nose, across, both * (1 - expf(-TURNS_IN_HAND_PER_S * dt_s))));
    const Vec3 palm = kneel->palm[SIDE_RIGHT];
    const Vec3 middle = vec3_lerp(palm, kneel->palm[SIDE_LEFT], 0.5f * both);
    Vec3 there = vec3_sub(middle, vec3_scale(hand->nose, hand->along_m * (1 - both)));
    there.z += LIES_OVER_PALM_M + 0.09f * fish->length_m;
    beat(hand, fish, kneel->both, dt_s);
    there.z += 0.012f * hand->pull * sinf(2 * hand->beats_s * TAU_F * BEATS_HZ);
    const float sticks = 1 - expf(-dt_s / 0.05f);
    hand->at = vec3_lerp(hand->at, there, hand->held_s < 0.3f ? sticks : 1);
    if (hand->hold != CATCH_IN_HAND) {
        return;
    }
    const float under_m = koi->pond.surface_m - hand->at.z;
    if (rng_unit(&hand->rng) < 9 * expf(-hand->held_s / 3) * dt_s && under_m < 0) {
        const float aside = rng_range(&hand->rng, -0.35f, 0.35f) * fish->length_m;
        splash(hand, vec3_add(hand->at, vec3_scale(hand->nose, aside)), 1, 0.1f);
    }
    if (around->sinks && hand->held_s > 1 && under_m > -OPENS_OVER_M) {
        const float faces = kneel->faces_rad; /* over her finger tips, away from her */
        hand->hold = CATCH_FALLS;
        hand->vel_mps = (Vec3){ SLIDES_MPS * cosf(faces), SLIDES_MPS * sinf(faces), 0 };
        tell(hand, CATCH_FREED, hand->at, 0.3f);
    }
}

/* It rests and beats by turns. When the pull is more than the fingers hold, it is out. */
static void beat(KoiCatch *hand, const KoiFish *fish, float both, float dt_s) {
    if (hand->beats_s > 0) {
        hand->beats_s -= dt_s;
        const float now = clampf(1 - hand->beats_s / BEATS_S, 0, 1);
        if (now < 0.5f) {
            return;
        }
        const float pull_n = koi_mass_kg(fish->length_m) *
                             lerpf(PULL_LEAST_MPS2, PULL_MOST_MPS2, hand->pull) *
                             expf(-hand->held_s / TIRES_S);
        const float hand_n = 2 * SLIME_FRICTION * PRESS_N * lerpf(0.4f, 1, hand->fits);
        const float holds_n = hand_n * (1 + both);
        if (pull_n > holds_n) {
            const Vec2 aside = { hand->nose.x, hand->nose.y };
            hand->hold = CATCH_FALLS;
            hand->vel_mps = (Vec3){ SLIPS_OUT_MPS * aside.x, SLIPS_OUT_MPS * aside.y,
                                    SLIPS_UP_MPS };
            splash(hand, hand->at, 6, 0.8f);
            tell(hand, CATCH_SLIPPED, hand->at, hand->pull);
        }
        return;
    }
    hand->rests_s -= dt_s;
    if (hand->rests_s <= 0) {
        hand->pull = rng_unit(&hand->rng);
        hand->beats_s = BEATS_S;
        hand->rests_s = rng_range(&hand->rng, RESTS_LEAST_S, RESTS_MOST_S);
        splash(hand, hand->at, 2 + (int32_t)(4 * hand->pull), 0.7f);
        tell(hand, CATCH_BEATS, hand->at, hand->pull);
    }
}

static void fall(KoiCatch *hand, Koi *koi, float dt_s) {
    /* away from the shore: she held it over the water */
    const Vec2 in = vec2_norm(vec2_sub(koi->pond.middle_m, (Vec2){ hand->at.x, hand->at.y }));
    hand->vel_mps = vec3_add(hand->vel_mps, (Vec3){ 2 * in.x * dt_s, 2 * in.y * dt_s,
                                                    -GRAVITY_MPS2 * dt_s });
    hand->at = vec3_add(hand->at, vec3_scale(hand->vel_mps, dt_s));
    hand->nose = vec3_norm((Vec3){ hand->nose.x, hand->nose.y, 0.12f * hand->vel_mps.z });
    const float under_m = koi->pond.surface_m - hand->at.z;
    if (under_m < 0.02f || hand->vel_mps.z > 0) {
        return;
    }
    const float mps = vec3_len(hand->vel_mps);
    const Vec3 there = { hand->at.x, hand->at.y, koi->pond.surface_m };
    const float hard = clampf((mps - SOFT_FALL_MPS) / (HARD_FALL_MPS - SOFT_FALL_MPS), 0, 1);
    koi_add_ring(koi, (Vec2){ there.x, there.y }, 1.5f + 1.5f * hard);
    splash(hand, there, 12 + (int32_t)(20 * hard), 0.8f * mps);
    tell(hand, CATCH_SPLASH, there, fminf(mps / HARD_FALL_MPS, 1));
    koi->fish[hand->which].now.under_m = under_m;
    koi->fish[hand->which].speed_mps = vec2_len((Vec2){ hand->vel_mps.x, hand->vel_mps.y });
    hand->hold = CATCH_NONE;
    koi->held = 0;
    for (int32_t i = 0; i < koi->count; i++) {
        if (far_from_body(koi, &koi->fish[i], there) < FALL_FRIGHT_M * hard) {
            startle(hand, koi, i, vec2_sub((Vec2){ there.x, there.y }, vec2_scale(in, 0.1f)), 0);
        }
    }
}

/* The fish as koi.c knows it is where she has it. */
static void show(const KoiCatch *hand, Koi *koi, float dt_s) {
    KoiFish *fish = &koi->fish[hand->which];
    fish->prev = fish->now;
    KoiPose *now = &fish->now;
    const float beats = hand->beats_s > 0 ? (0.4f + 0.6f * hand->pull) *
                                                sinf(PI_F * hand->beats_s / BEATS_S)
                                          : 0;
    now->at_m = (Vec2){ hand->at.x, hand->at.y };
    now->under_m = koi->pond.surface_m - hand->at.z;
    now->heading_rad = atan2f(hand->nose.y, hand->nose.x);
    now->bend_rad = 0.9f * beats * sinf(TAU_F * BEATS_HZ * hand->beats_s);
    now->beat_share = 1.5f * beats;
    now->beat_rad = fmodf(now->beat_rad, TAU_F);
    fish->prev.beat_rad = now->beat_rad;
    now->beat_rad += TAU_F * BEATS_HZ * dt_s;
}

static void splash(KoiCatch *hand, Vec3 at, int32_t count, float mps) {
    for (int32_t i = 0; i < count; i++) {
        const float turn = TAU_F * rng_unit(&hand->rng);
        const float out = mps * rng_range(&hand->rng, 0.15f, 0.85f);
        hand->drops[hand->dropped++ % CATCH_WATER_DROPS] = (WaterDrop){
            vec3_add(at, (Vec3){ DROPS_FROM_M * cosf(turn), DROPS_FROM_M * sinf(turn), 0.01f }),
            { out * cosf(turn), out * sinf(turn), mps * rng_range(&hand->rng, 0.7f, 2.0f) },
            rng_range(&hand->rng, DROP_LEAST_M, DROP_MOST_M)
        };
    }
}

static void step_drops(KoiCatch *hand, Koi *koi, float dt_s) {
    for (int32_t i = 0; i < CATCH_WATER_DROPS; i++) {
        WaterDrop *drop = &hand->drops[i];
        if (drop->size_m <= 0) {
            continue;
        }
        drop->vel_mps.z -= GRAVITY_MPS2 * dt_s;
        drop->vel_mps = vec3_scale(drop->vel_mps, 1 - DROP_AIR_PER_S * dt_s);
        drop->at = vec3_add(drop->at, vec3_scale(drop->vel_mps, dt_s));
        if (drop->at.z < koi->pond.surface_m && drop->vel_mps.z < 0) {
            const Vec2 at = { drop->at.x, drop->at.y };
            if (koi_shore(&koi->pond, at) < 1 && rng_unit(&hand->rng) < 0.3f) {
                koi_add_ring(koi, at, DROPS_RING);
                tell(hand, CATCH_DRIP, drop->at, drop->size_m / DROP_MOST_M);
            }
            drop->size_m = 0;
        }
    }
}

static void tell(KoiCatch *hand, CatchEventKind kind, Vec3 at, float hard) {
    hand->events[kind] = (CatchEvent){ hand->events[kind].count + 1, at, hard };
}

uint32_t koi_catch_hash(const KoiCatch *hand) {
    const uint32_t whole[] = { (uint32_t)hand->hold, (uint32_t)hand->which, hand->dropped,
                               hand->rng.state,
                               (uint32_t)(hand->was_in_water | hand->has_prev << 1 |
                                          hand->stood[0] << 2 | hand->stood[1] << 3) };
    const float parts[] = { hand->held_s,  hand->fits,    hand->along_m, hand->rests_s,
                            hand->beats_s, hand->pull,    hand->wet };
    const Vec3 ways[] = { hand->at, hand->nose, hand->vel_mps, hand->prev_head };
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, whole, sizeof whole);
    hash = fnv1a_bytes(hash, parts, sizeof parts);
    hash = fnv1a_bytes(hash, ways, sizeof ways);
    hash = fnv1a_bytes(hash, hand->startle_s, sizeof hand->startle_s);
    hash = fnv1a_bytes(hash, hand->startled_by, sizeof hand->startled_by);
    return fnv1a_bytes(hash, hand->drops, sizeof hand->drops);
}
