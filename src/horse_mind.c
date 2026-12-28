/* horse_mind: what the horse notices and decides, and what it does with its head, ears and tail. A
 * part of horse.c. */
#include "hash.h"
#include "horse.h"

#define KNOWS_HER_M 9.0f /* so near it gets used to her */
#define USED_TO_IT_S 40.0f
#define QUIET_MPS 2.2f
#define HEARS_HER_M 14.0f
#define SWORD_M 3.4f /* a cut so near is too much */
#define FRIGHT_COSTS 0.5f /* of its trust */
#define CALMS_S 5.0f
#define PASTURE_M 9.0f
#define COMES_TO_M 1.5f
#define PASSES_M 0.9f /* so near a point of its way it goes on to the next */
#define DRINKS_WITHIN_M 40.0f
#define LOOKS_ANEW_S 1.2f
#define GIVES_UP_S 4.0f
#define NEAR_ENOUGH_M 6.0f /* when it gets no nearer: she stands between trunks */
#define HEARS_WHISTLE_M 150.0f
#define EAR_SALT 0x0e4a45e5u
#define EAR_HOLDS_S 2.3f

void horse_change_to(Horse *horse, HorseMood mood) {
    Rng *rng = &horse->rng;
    horse->mood = mood;
    horse->mood_s = 0;
    horse->until_s = mood == HORSE_GRAZES    ? rng_range(rng, 12, 26)
                     : mood == HORSE_LISTENS ? rng_range(rng, 3, 7)
                     : mood == HORSE_DRINKS  ? rng_range(rng, 16, 26)
                     : mood == HORSE_SHIES   ? rng_range(rng, 4, 6)
                     : mood == HORSE_COMES   ? 70
                                             : 40;
    horse->look_rad = rng_range(rng, -0.9f, 0.9f);
    if (mood == HORSE_WAITS) { /* where she leaves it, it stays */
        horse->home_m = horse_at(horse);
    }
}

void horse_whistled(Horse *horse, Vec2 from_m) {
    const bool is_free = horse->mood != HORSE_RIDDEN && horse->mood != HORSE_SHIES;
    if (!horse->is_there || !is_free ||
        vec2_len(vec2_sub(from_m, horse_at(horse))) > HEARS_WHISTLE_M) {
        return;
    }
    horse->feared_m = horse->goal_m = from_m;
    horse->way = (HorseWay){ 0 };
    horse->barred_s = 0;
    horse_change_to(horse, horse->trust >= HORSE_TRUSTS ? HORSE_COMES : HORSE_LISTENS);
    horse->calls += horse->mood == HORSE_COMES;
}

void horse_frighten(Horse *horse, Vec2 from_m) {
    if (!horse->is_there) {
        return;
    }
    horse->alarm = 1;
    horse->feared_m = from_m;
    horse->snorts++;
    if (horse->mood != HORSE_RIDDEN) {
        horse_change_to(horse, HORSE_SHIES);
    }
}

static void know_her(Horse *horse, const HorseSurroundings *around) {
    const Vec2 her = { around->her->pos.x, around->her->pos.y };
    const float far_m = vec2_len(vec2_sub(her, horse_at(horse)));
    const float goes_mps = hypotf(around->her->vel.x, around->her->vel.y);
    if (around->she_cuts && far_m < SWORD_M && horse->alarm < 0.3f) {
        horse->trust *= FRIGHT_COSTS;
        horse_frighten(horse, her);
    } else if (far_m < KNOWS_HER_M && goes_mps < QUIET_MPS) {
        horse->trust = fminf(horse->trust + around->dt_s / USED_TO_IT_S, 1);
    }
    /* somebody comes: it looks up from the grass */
    if (horse->mood == HORSE_GRAZES && horse->mood_s > 3 && far_m < HEARS_HER_M && goes_mps > 1) {
        horse->feared_m = her;
        horse_change_to(horse, HORSE_LISTENS);
        horse->look_rad = 0;
    }
    if (horse->mood == HORSE_COMES || horse->mood == HORSE_WAITS) {
        horse->goal_m = horse->feared_m = her;
    }
}

/* From point to point, and past one where nothing is in between; the last piece straight to her. */
static void follow_way(Horse *horse, const HorseSurroundings *around) {
    HorseWay *way = &horse->way;
    const bool stands = horse->walker.speed_mps < 0.1f && way->next < way->count;
    horse->barred_s = stands ? horse->barred_s + around->dt_s : 0;
    if (horse->barred_s > LOOKS_ANEW_S && horse->barred_s <= LOOKS_ANEW_S + around->dt_s) {
        /* it went aside, and from there the next point is barred */
        horse_way_find(way, around->land, around->colliders, horse_at(horse), horse->feared_m);
    }
    while (way->next < way->count) {
        const bool is_hers = way->next == way->count - 1 && !way->ends_short;
        const float left_m = vec2_len(vec2_sub(way->point[way->next], horse_at(horse)));
        if (left_m >= (is_hers ? COMES_TO_M : PASSES_M)) {
            break;
        }
        way->next++;
    }
    if (way->next + 1 < way->count) { /* it has run past one: it does not turn back for it */
        const Vec2 on = vec2_sub(way->point[way->next + 1], way->point[way->next]);
        way->next += vec2_dot(vec2_sub(horse_at(horse), way->point[way->next]), on) > 0;
    }
    if (way->next + 1 < way->count && horse_can_go(horse, around, way->point[way->next + 1])) {
        way->next++;
    }
    if (way->next < way->count) {
        horse->goal_m = way->point[way->next];
    }
}

/* after each look about: on with the grass, to the water, or a few steps to where it is greener */
static void choose_next(Horse *horse) {
    if (horse->mood == HORSE_GRAZES || horse->mood == HORSE_DRINKS || horse->mood == HORSE_SHIES) {
        horse_change_to(horse, HORSE_LISTENS);
        return;
    }
    const float pick = rng_unit(&horse->rng);
    const bool is_far = vec2_len(vec2_sub(horse->home_m, horse_at(horse))) > 2 * PASTURE_M;
    const bool is_thirsty = horse->has_water && pick < 0.25f &&
                            vec2_len(vec2_sub(horse->drink_m, horse_at(horse))) < DRINKS_WITHIN_M;
    if (is_thirsty && !is_far) {
        horse_change_to(horse, HORSE_DRINKS);
    } else if (pick < 0.6f || is_far) {
        horse_change_to(horse, HORSE_WANDERS);
        const Vec2 out = vec2_rot((Vec2){ PASTURE_M * sqrtf(rng_unit(&horse->rng)), 0 },
                                  rng_range(&horse->rng, -PI_F, PI_F));
        horse->goal_m = vec2_add(horse->home_m, out);
    } else {
        horse_change_to(horse, HORSE_GRAZES);
    }
}

void horse_mind_step(Horse *horse, const HorseSurroundings *around) {
    horse->mood_s += around->dt_s;
    horse->alarm *= expf(-around->dt_s / CALMS_S);
    if (around->her) {
        know_her(horse, around);
    }
    if (horse->mood == HORSE_COMES) {
        follow_way(horse, around);
    }
    const float left_m = vec2_len(vec2_sub(horse->goal_m, horse_at(horse)));
    if (horse->mood == HORSE_RIDDEN) {
        return;
    }
    const bool is_stopped = horse->mood_s > 2 && horse->walker.speed_mps < 0.1f &&
                            vec2_len(vec2_sub(horse->feared_m, horse_at(horse))) < NEAR_ENOUGH_M;
    const bool has_come =
        is_stopped || (horse->way.next == horse->way.count && left_m < COMES_TO_M + 0.2f);
    const bool gets_no_nearer = horse->barred_s > GIVES_UP_S ||
                                (horse->way.ends_short && horse->way.next == horse->way.count);
    if (horse->mood == HORSE_COMES && gets_no_nearer) { /* it calls, so she knows where it is */
        horse_change_to(horse, HORSE_WAITS);
        horse->calls++;
    } else if (horse->mood == HORSE_COMES && has_come) {
        horse_change_to(horse, HORSE_WAITS);
    } else if (horse->mood == HORSE_PARADES && left_m < 2) {
        horse_change_to(horse, HORSE_LISTENS);
    } else if (horse->mood == HORSE_WANDERS && left_m < 1) {
        horse_change_to(horse, HORSE_GRAZES);
    } else if (horse->mood_s > horse->until_s) {
        choose_next(horse);
    }
}

/* An ear turns by itself to this and that and stays there a while. */
static float ear_turns(int32_t ear, float t) {
    const float pick = hash_unit((int32_t)floorf(t / EAR_HOLDS_S + 0.43f * (float)ear), ear, EAR_SALT);
    return pick < 0.35f ? -0.35f : pick < 0.6f ? 0.2f : 0.9f;
}

/* two or three strokes to the flies at its flanks, now and then */
static float tail_swishes(float t) {
    const float at = fmodf(t + 2.3f, 6.7f);
    return at < 1.9f ? 0.75f * sinf(TAU_F * at / 0.95f) * smoothf(0, 0.2f, at) * smoothf(1.9f, 1.5f, at)
                     : 0;
}

/* it looks at it with pricked ears, stretches over it, and lifts its head to land; or it throws it
 * up and will not go */
static void bear_a_jump(const HorseJump *jump, HorseBearing *out) {
    if (jump->refuses) {
        out->neck_rad = 1.15f;
        out->nose_rad = -0.30f;
        out->ear[0] = out->ear[1] = -0.8f;
        out->quick = 2.6f;
    } else if (jump->does != HORSE_JUMP_NOT) {
        const float share = horse_jump_share(jump);
        const bool flies = jump->does == HORSE_JUMP_FLIES;
        out->neck_rad = flies ? lerpf(0.40f, 0.62f, smoothf(0.45f, 1, share)) : 0.72f;
        out->nose_rad = flies ? -0.55f : -0.62f;
        out->ear[0] = out->ear[1] = 1;
        out->quick = 2;
    }
}

HorseBearing horse_bearing_of(const Horse *horse) {
    const Vec2 to = vec2_sub(horse->feared_m, horse_at(horse));
    const float there =
        clampf(remainderf(atan2f(to.y, to.x) - horse->walker.heading_rad, TAU_F), -1.3f, 1.3f);
    const float t = horse->mood_s, flick = fmodf(t, 4.3f) < 0.14f ? -1.0f : 0;
    const float goes = horse->walker.speed_mps;
    /* the faster, the longer it makes its neck */
    HorseBearing out = { .neck_rad = lerpf(0.80f, 0.42f, clampf((goes - 3) / 6, 0, 1)),
                         .nose_rad = lerpf(-0.95f, -0.62f, clampf((goes - 3) / 6, 0, 1)),
                         .ear = { 0.5f + flick, 0.6f },
                         .tail_rad = goes < 2 ? tail_swishes(t) : 0,
                         .shifts = sinf(0.4f * t) > 0 ? 1.0f : -1.0f,
                         .quick = 1 };
    switch (horse->mood) {
    case HORSE_GRAZES:
        out.grazes = true;
        out.look_rad = 0.35f * sinf(0.5f * t);
        /* it takes a tuft between its teeth and tears it off with a jerk of the head */
        out.nose_rad = fmodf(t, 4.4f) < 3.1f ? 0.13f * powf(fmaxf(sinf(6.6f * t), 0), 6) : 0;
        out.ear[0] = 0.6f * ear_turns(0, t) + flick;
        out.ear[1] = 0.6f * ear_turns(1, t);
        break;
    case HORSE_DRINKS:
        out.grazes = vec2_len(vec2_sub(horse->drink_m, horse_at(horse))) < 0.3f && goes < 0.05f;
        out.lips_least_m = horse->water_m - 0.02f;
        out.nose_rad = out.grazes ? 0 : out.nose_rad;
        out.quick = 0.7f;
        break;
    case HORSE_LISTENS:
        out.neck_rad = 1.05f;
        out.nose_rad = -0.72f;
        out.look_rad = horse->look_rad == 0 ? there : horse->look_rad * (fmodf(t, 5) < 2.7f ? 1 : -0.5f);
        out.ear[0] = ear_turns(0, t);
        out.ear[1] = ear_turns(1, t + 1);
        break;
    case HORSE_SHIES:
        out.neck_rad = goes > 2 ? 0.75f : 1.1f;
        out.nose_rad = -0.55f;
        out.look_rad = goes > 2 ? 0.3f * there : there;
        out.ear[0] = out.ear[1] = goes > 2 ? -0.7f : 1;
        out.quick = 2.2f;
        break;
    case HORSE_COMES:
    case HORSE_WAITS:
        out.neck_rad = goes > 2 ? 0.7f : 0.85f;
        out.look_rad = goes > 0.5f ? 0 : 0.7f * there;
        out.ear[0] = out.ear[1] = 0.9f;
        break;
    case HORSE_WANDERS: out.neck_rad = 0.55f; break;
    case HORSE_PARADES: break;
    case HORSE_RIDDEN: { /* one ear listens to her; running hard it lays both back */
        const float runs = smoothf(6.5f, 9, goes);
        out.neck_rad += 0.12f + 0.35f * horse->alarm;
        out.ear[0] = lerpf(fmodf(t, 5) < 1.6f ? -0.5f : 0.8f, -0.7f, runs);
        out.ear[1] = lerpf(fmodf(t + 2, 7) < 1.6f ? -0.5f : 0.8f, -0.6f, runs);
        out.quick = 1 + horse->alarm;
        bear_a_jump(&horse->jump, &out);
        break;
    }
    }
    return out;
}
