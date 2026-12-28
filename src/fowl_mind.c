/* what a flock fears, and what it does next */
#include <math.h>

#include "fowl.h"
#include "roof_fire.h"

/* TASTE, all of it: how long they stay, how far they go */
#define FEEDS_S 45.0f
#define ROOSTS_S 14.0f
#define CROW_SITS_S 22.0f
#define CIRCLES_S 50.0f
#define BURST_S 0.9f
#define HERON_CLIMBS_S 2.2f
#define WHEEL_M 7.5f
#define WHEEL_OVER_M 2.2f /* the highest thing below its round */
#define FIRE_ROUND_M 11.0f
#define FIRE_OVER_M 9.0f
#define FEARS_FIRE_M 13.0f
#define SEES_FIRE_M 80.0f
#define SHELTERS_MM_H 2.5f
#define ROOSTS_BELOW (-0.07f) /* of the sun's height: some four degrees under the horizon */
#define SHOT_SEEN_S 1.1f      /* so far ahead they see where an arrow goes */
#define SHOT_WIDE_M 4.5f
#define RIPPLES_S_PER_M 0.05f /* the fright goes through a flock */
#define STARTLED_S 0.12f
#define CASUAL_S 1.6f
#define HERON_GOES_M 14.0f

static void leaves(Fowls *fowls, FowlFlock *flock, FlockMood mood, float within_s);
static bool finds_roost(Fowls *fowls, FowlFlock *flock, const FowlSurroundings *around);
static bool finds_ground(Fowls *fowls, FowlFlock *flock, const FowlSurroundings *around);
static void comes_down(Fowls *fowls, FowlFlock *flock, const FowlSurroundings *around);
static void goes_round(FowlFlock *flock, const FowlSurroundings *around);

/* above 1: they do not stay; out_from: what they fear most */
static float fear_at(const FowlSurroundings *around, FowlKind kind, Vec3 at, Vec3 *out_from) {
    float most = 0;
    for (int32_t i = 0; i < around->threat_count; i++) {
        const FowlThreat *threat = &around->threats[i];
        Vec3 from = threat->at;
        float fear;
        if (threat->is_shot) {
            const Vec3 off = vec3_sub(at, threat->at);
            const float in_s = clampf(vec3_dot(off, threat->mps) /
                                          fmaxf(vec3_dot(threat->mps, threat->mps), 1), 0, 9);
            from = vec3_add(threat->at, vec3_scale(threat->mps, in_s));
            fear = in_s < SHOT_SEEN_S ? SHOT_WIDE_M / fmaxf(vec3_len(vec3_sub(at, from)), 0.1f) : 0;
        } else {
            const Vec3 off = vec3_sub(at, threat->at);
            const float far_m = fmaxf(vec3_len(off), 0.1f);
            const float comes_mps = fmaxf(vec3_dot(threat->mps, off) / far_m, 0);
            const float haste = 0.7f + 0.25f * comes_mps; /* whoever stands may come nearer */
            fear = fmaxf(threat->shyness * haste * FOWL_BUILD[kind].shy_m, threat->within_m) / far_m;
        }
        if (fear > most) {
            most = fear;
            *out_from = from;
        }
    }
    const Vec2 off = flames_way_off(&around->flames, (Vec2){ at.x, at.y }, FEARS_FIRE_M);
    if (vec2_len(off) > 0 && most < 1.5f) {
        most = 1.5f;
        *out_from = (Vec3){ at.x - off.x, at.y - off.y, at.z - 1 };
    }
    return most;
}

static bool is_on_wing(const FowlFlock *flock) {
    return flock->mood != FLOCK_FEEDS && flock->mood != FLOCK_ROOSTS;
}

/* The most frightened of those that sit; it is seen by the others. */
static float fear_of_flock(Fowls *fowls, FowlFlock *flock, const FowlSurroundings *around) {
    float most = 0;
    for (int32_t i = 0; i < flock->count; i++) {
        const Fowl *bird = &fowls->all[flock->first + i];
        Vec3 from = { 0, 0, 0 };
        const float fear = bird->sits ? fear_at(around, flock->kind, bird->now.at, &from) : 0;
        if (fear > most) {
            most = fear;
            flock->feared = from;
        }
    }
    return most;
}

static void change_to(FowlFlock *flock, FlockMood mood, float until_s) {
    flock->mood = mood;
    flock->mood_s = 0;
    flock->until_s = until_s;
}

/* where a flock wants to be in such weather and at such an hour */
static bool suits(const FowlFlock *flock, RoostKind kind, const FowlSurroundings *around) {
    const bool is_wet = around->rain_mm_h > SHELTERS_MM_H, is_night = around->sun_up < ROOSTS_BELOW;
    if (is_night || (is_wet && flock->kind == FOWL_CROW)) {
        return kind == ROOST_CROWN;
    }
    if (is_wet) {
        return kind == ROOST_EAVES;
    }
    return flock->kind == FOWL_SPARROW ? kind == ROOST_RIDGE || kind == ROOST_FENCE
                                       : kind == ROOST_RIDGE || kind == ROOST_POST ||
                                             kind == ROOST_CROWN;
}

void fowl_think(Fowls *fowls, FowlFlock *flock, const FowlSurroundings *around) {
    flock->mood_s += around->dt_s;
    Vec3 sum = { 0, 0, 0 };
    int32_t sitting = 0;
    for (int32_t i = 0; i < flock->count; i++) {
        sum = vec3_add(sum, fowls->all[flock->first + i].now.at);
        sitting += fowls->all[flock->first + i].sits && !fowls->all[flock->first + i].goes;
    }
    flock->middle = vec3_scale(sum, 1 / (float)flock->count);
    const bool is_heron = flock->kind == FOWL_HERON;
    const float fear = fear_of_flock(fowls, flock, around);
    const bool on_roost = flock->mood == FLOCK_ROOSTS;
    const bool is_lost = on_roost && !fowl_roost_holds(&fowls->roosts[flock->roost], around);
    if ((fear > 1 || is_lost) && (!is_on_wing(flock) || flock->mood == FLOCK_COMES_DOWN)) {
        leaves(fowls, flock, FLOCK_BURSTS, STARTLED_S);
        flock->until_s = is_heron ? HERON_CLIMBS_S : BURST_S;
        return;
    }
    const bool must_shelter = !is_heron && (around->rain_mm_h > SHELTERS_MM_H ||
                                            around->sun_up < ROOSTS_BELOW);
    const RoofFires *roofs = around->roofs;
    switch (flock->mood) {
    case FLOCK_FEEDS:
        if (!is_heron && (must_shelter || flock->mood_s > flock->until_s) &&
            finds_roost(fowls, flock, around)) {
            leaves(fowls, flock, FLOCK_COMES_DOWN, CASUAL_S);
        }
        break;
    case FLOCK_ROOSTS: {
        const bool is_out_of_place =
            must_shelter && !suits(flock, fowls->roosts[flock->roost].kind, around);
        if (is_out_of_place) {
            if (finds_roost(fowls, flock, around)) {
                leaves(fowls, flock, FLOCK_COMES_DOWN, CASUAL_S);
            }
        } else if (!must_shelter && flock->mood_s > flock->until_s) {
            const bool goes = flock->kind == FOWL_SPARROW ? finds_ground(fowls, flock, around)
                                                          : finds_roost(fowls, flock, around);
            if (goes) {
                leaves(fowls, flock, FLOCK_COMES_DOWN, CASUAL_S);
            } else {
                flock->mood_s = 0;
            }
        }
        break;
    }
    case FLOCK_BURSTS:
        if (flock->mood_s < flock->until_s) {
            break;
        }
        if (flock->kind == FOWL_SPARROW) {
            goes_round(flock, around);
        } else if (flock->kind == FOWL_CROW && roofs->burning > 0) {
            for (int32_t i = 0; i < around->village->house_count; i++) {
                const Vec3 fire = roofs->all[i].middle_m;
                if (roofs->all[i].burning > 0 &&
                    vec3_len(vec3_sub(fire, flock->middle)) < SEES_FIRE_M) {
                    flock->round = (Vec2){ fire.x, fire.y };
                    flock->round_m = FIRE_ROUND_M;
                    flock->round_z = fire.z + FIRE_OVER_M;
                    flock->side = 1;
                    flock->gone_rad = 0;
                    change_to(flock, FLOCK_CIRCLES, CIRCLES_S);
                }
            }
        }
        if (flock->mood == FLOCK_BURSTS) {
            comes_down(fowls, flock, around);
        }
        break;
    case FLOCK_WHEELS:
    case FLOCK_CIRCLES:
        flock->gone_rad += FOWL_BUILD[flock->kind].cruise_mps / flock->round_m * around->dt_s;
        if (flock->mood == FLOCK_WHEELS ? flock->gone_rad > flock->until_s
                                        : flock->mood_s > flock->until_s || roofs->burning == 0) {
            comes_down(fowls, flock, around);
        }
        break;
    case FLOCK_COMES_DOWN:
        if (sitting == flock->count) {
            const float again = lerpf(0.7f, 1.6f, rng_unit(&fowls->rng));
            const float stays_s = flock->kind == FOWL_CROW ? CROW_SITS_S : ROOSTS_S;
            change_to(flock, flock->to_ground ? FLOCK_FEEDS : FLOCK_ROOSTS,
                      again * (flock->to_ground ? FEEDS_S : stays_s));
        }
        break;
    }
}

/* Those nearest to what they fear go first. */
static void leaves(Fowls *fowls, FowlFlock *flock, FlockMood mood, float within_s) {
    float nearest_m = INFINITY;
    for (int32_t i = 0; i < flock->count; i++) {
        const Fowl *bird = &fowls->all[flock->first + i];
        nearest_m = fminf(nearest_m, vec3_len(vec3_sub(bird->now.at, flock->feared)));
    }
    for (int32_t i = 0; i < flock->count; i++) {
        Fowl *bird = &fowls->all[flock->first + i];
        const float far_m = vec3_len(vec3_sub(bird->now.at, flock->feared)) - nearest_m;
        const float ripples_s = mood == FLOCK_BURSTS ? RIPPLES_S_PER_M * far_m : 0;
        bird->goes = bird->sits;
        bird->waits_s = fminf(ripples_s, 0.5f) + within_s * rng_unit(&fowls->rng);
    }
    change_to(flock, mood, 0);
}

/* Down where they can; as long as there is no such place, once more round. */
static void comes_down(Fowls *fowls, FowlFlock *flock, const FowlSurroundings *around) {
    const bool found = flock->kind == FOWL_HERON ? finds_ground(fowls, flock, around)
                                                 : finds_roost(fowls, flock, around);
    if (found) {
        change_to(flock, FLOCK_COMES_DOWN, 0);
    } else {
        goes_round(flock, around);
    }
}

static void goes_round(FowlFlock *flock, const FowlSurroundings *around) {
    const Vec3 at = flock->middle;
    const Vec2 off = vec2_norm(vec2_sub((Vec2){ at.x, at.y },
                                        (Vec2){ flock->feared.x, flock->feared.y }));
    /* the round begins where they are, and goes on the way they fly */
    flock->side = hash_unit(floor_to_i32(at.x), floor_to_i32(at.y), 0x51deu) < 0.5f ? -1 : 1;
    const Vec2 in = { -off.y * flock->side, off.x * flock->side };
    flock->round_m = flock->kind == FOWL_SPARROW ? WHEEL_M : 2 * WHEEL_M;
    flock->round = vec2_add((Vec2){ at.x, at.y }, vec2_scale(in, flock->round_m));
    float top_m = at.z;
    for (int32_t i = 0; i < 12; i++) {
        const float turn = TAU_F * (float)i / 12;
        const Vec2 on = { flock->round.x + flock->round_m * cosf(turn),
                          flock->round.y + flock->round_m * sinf(turn) };
        top_m = fmaxf(top_m, fowl_top_m(around, on, FOWL_NOWHERE));
    }
    flock->round_z = top_m + WHEEL_OVER_M;
    flock->gone_rad = 0;
    change_to(flock, FLOCK_WHEELS, 0.95f * TAU_F);
}

static bool is_taken(const Fowls *fowls, const FowlFlock *flock, int32_t roost) {
    for (int32_t i = 0; i < fowls->flock_count; i++) {
        if (&fowls->flocks[i] != flock && fowls->flocks[i].roost == roost) {
            return true;
        }
    }
    return false;
}

static bool finds_roost(Fowls *fowls, FowlFlock *flock, const FowlSurroundings *around) {
    int32_t best = FOWL_NOWHERE;
    float best_score = -INFINITY;
    for (int32_t i = 0; i < fowls->roost_count; i++) {
        const FowlRoost *roost = &fowls->roosts[i];
        const Vec3 at = vec3_lerp(roost->from, roost->to, 0.5f);
        Vec3 from;
        if (i == flock->roost || !suits(flock, roost->kind, around) || is_taken(fowls, flock, i) ||
            fear_at(around, flock->kind, at, &from) > 0.75f || !fowl_roost_holds(roost, around)) {
            continue;
        }
        const float near_ = flock->kind == FOWL_CROW ? 0.3f : 1; /* a crow goes farther */
        const float score =
            9 * rng_unit(&fowls->rng) - near_ * vec3_len(vec3_sub(at, flock->middle));
        if (score > best_score) {
            best_score = score;
            best = i;
        }
    }
    if (best != FOWL_NOWHERE) {
        flock->roost = best;
        flock->to_ground = false;
    }
    return best != FOWL_NOWHERE;
}

static bool finds_ground(Fowls *fowls, FowlFlock *flock, const FowlSurroundings *around) {
    const bool is_heron = flock->kind == FOWL_HERON;
    const Vec3 *places = is_heron ? fowls->shallows : fowls->grounds;
    const int32_t count = is_heron ? fowls->shallow_count : fowls->ground_count;
    int32_t best = FOWL_NOWHERE;
    float best_score = -INFINITY;
    for (int32_t i = 0; i < count; i++) {
        Vec3 from;
        const float far_m = vec3_len(vec3_sub(places[i], flock->middle));
        if (fear_at(around, flock->kind, places[i], &from) > 0.6f ||
            (is_heron && far_m < HERON_GOES_M)) {
            continue;
        }
        const float score = 9 * rng_unit(&fowls->rng) - (is_heron ? 0 : far_m);
        if (score > best_score) {
            best_score = score;
            best = i;
        }
    }
    if (best != FOWL_NOWHERE) {
        flock->ground = best;
        flock->to_ground = true;
    }
    return best != FOWL_NOWHERE;
}
