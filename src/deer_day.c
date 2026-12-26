/* deer_day: what the hours bring a herd, how it gets used to her, and what the tame one does when
 * she stands beside it. A part of deer.c. */
#include "deer_parts.h"

/* The sun's height, as its sine, while they are at the water: about an hour before it rises to an
 * hour after, and the same at dusk. */
#define DRINKS_FROM (-0.16f)
#define DRINKS_TO 0.22f
#define RESTS_FROM_H 10.75f
#define RESTS_TO_H 13.5f

#define WATER_WITHIN_M 75.0f
#define ABREAST_M 1.3f /* on the bank, side by side */
#define LIPS_AHEAD 0.55f /* of the withers' height, from the middle of the trunk */

#define USED_TO_IT_S 150.0f /* so long quietly beside them, and they are used to her */
#define USED_MOST 0.75f
#define BESIDE_M 16.0f
#define KNOWS_HER_M 20.0f /* farther off she is just somebody */
#define SLOW_MPS 1.4f /* above that she is less and less welcome, up to: */
#define FAST_MPS 2.2f

#define ATTENDS_M 6.0f
#define FORGETS_HER_M 9.0f
#define STILL_MPS 0.15f
#define STILL_S 1.0f
#define SEES_BOW_M 7.0f
#define DEEP 0.6f /* of her bow: it is meant */
#define UP_AGAIN 0.3f
#define BREATH_LEAST_S 0.9f
#define BREATH_MOST_S 1.4f
#define BORED_S 40.0f

HerdHour deer_hour_at(const DeerHerd *herd, const DeerSurroundings *around) {
    if (herd->has_water && around->sun_up > DRINKS_FROM && around->sun_up < DRINKS_TO) {
        return HERD_DRINKS;
    }
    return around->hour > RESTS_FROM_H && around->hour < RESTS_TO_H ? HERD_RESTS : HERD_GRAZES;
}

static float water_over(MappedLand land, Vec2 at_m, float *out_level_m) {
    *out_level_m = biomes_water_level_m(land.biomes, land.terrain, at_m);
    return *out_level_m - terrain_height(land.terrain, at_m.x, at_m.y);
}

/* where the way from the land into the water meets it, seen from `from_m`; false: nowhere */
static bool shore_from(MappedLand land, Vec2 from_m, Vec2 along, float far_m, Vec2 *out_m) {
    float level_m;
    for (float t = 0; t < far_m; t += 0.25f) {
        const Vec2 at = vec2_add(from_m, vec2_scale(along, t));
        if (water_over(land, at, &level_m) > 0.03f) {
            *out_m = at;
            return t > 0;
        }
    }
    return false;
}

/* The nearest bank, and a place on it for each. Once, when they settle. */
void deer_find_water(DeerHerd *herd, MappedLand land) {
    const int32_t WAYS = 32;
    herd->has_water = false;
    if (!land.biomes->biome) {
        return;
    }
    Vec2 shore = { 0, 0 }, along = { 0, 0 };
    float nearest_m = WATER_WITHIN_M;
    for (int32_t i = 0; i < WAYS; i++) {
        const Vec2 way = vec2_rot((Vec2){ 1, 0 }, TAU_F * (float)i / (float)WAYS);
        Vec2 at;
        if (shore_from(land, herd->home_m, way, nearest_m, &at)) {
            nearest_m = vec2_len(vec2_sub(at, herd->home_m));
            shore = at;
            along = way;
        }
    }
    if (nearest_m >= WATER_WITHIN_M) {
        return;
    }
    (void)water_over(land, shore, &herd->water_m);
    herd->has_water = true;
    const Vec2 aside = { -along.y, along.x };
    for (int32_t i = 0; i < DEER_MAX; i++) {
        const float aside_m = ABREAST_M * (float)((i + 1) / 2) * (i % 2 ? 1.0f : -1.0f);
        const Vec2 beside = vec2_add(shore, vec2_scale(aside, aside_m));
        const Vec2 back = vec2_add(beside, vec2_scale(along, -6));
        Vec2 edge;
        if (!shore_from(land, back, along, 12, &edge)) {
            edge = shore;
        }
        const float h = DEER_BUILD[i == 1 ? DEER_STAG : i == 2 ? DEER_FAWN : DEER_HIND].shoulder_m;
        herd->drink[i] = (DeerDrink){ vec2_sub(edge, vec2_scale(along, LIPS_AHEAD * h)),
                                      atan2f(along.y, along.x) };
    }
}

static Vec2 to_her(const Moment *now, const Deer *deer) {
    const Vec3 her = now->around->her->pos;
    return vec2_sub((Vec2){ her.x, her.y }, at_of(deer));
}

float deer_familiar(const Moment *now, const Deer *deer) {
    const DeerSurroundings *around = now->around;
    if (!around->her || around->she_is_armed || around->she_cuts ||
        vec2_len(to_her(now, deer)) > KNOWS_HER_M) {
        return 0;
    }
    const float goes_mps = hypotf(around->her->vel.x, around->her->vel.y);
    const float used = deer->is_tame ? 1 : USED_MOST * now->herd->trust;
    return used * clampf((FAST_MPS - goes_mps) / (FAST_MPS - SLOW_MPS), 0, 1);
}

void deer_know_her(const Moment *now) {
    const DeerSurroundings *around = now->around;
    DeerHerd *herd = now->herd;
    if (!around->her) {
        return;
    }
    const float goes_mps = hypotf(around->her->vel.x, around->her->vel.y);
    herd->still_s = goes_mps < STILL_MPS ? herd->still_s + around->dt_s : 0;
    float nearest_m = BESIDE_M;
    for (int32_t i = 0; i < herd->count; i++) {
        nearest_m = fminf(nearest_m, vec2_len(to_her(now, &herd->deer[i])));
    }
    if (nearest_m < BESIDE_M && herd->calm_s > 0 && goes_mps < SLOW_MPS && !around->she_is_armed) {
        herd->trust = fminf(herd->trust + around->dt_s / USED_TO_IT_S, 1);
    }
    /* the moment she comes up again out of a deep bow */
    const bool was_down = herd->she_is_down;
    herd->she_is_down = around->her_bow > (was_down ? UP_AGAIN : DEEP);
    for (int32_t i = 0; i < herd->count && was_down && !herd->she_is_down; i++) {
        Deer *deer = &herd->deer[i];
        if (deer->is_tame && vec2_len(to_her(now, deer)) < SEES_BOW_M) {
            deer->answers_s = rng_range(&herd->rng, BREATH_LEAST_S, BREATH_MOST_S);
            deer->bored_s = 0;
        }
    }
}

bool deer_tame_decides(const Moment *now, Deer *deer) {
    const DeerSurroundings *around = now->around;
    DeerHerd *herd = now->herd;
    deer->bored_s = fmaxf(deer->bored_s - around->dt_s, 0);
    if (!deer->is_tame || !around->her || around->she_is_armed) {
        return false;
    }
    const Vec2 way = to_her(now, deer);
    const float far_m = vec2_len(way);
    const bool is_with_her = deer->mood == DEER_ATTENDS || deer->mood == DEER_BOWS;
    if (!is_with_her && ((herd->still_s < STILL_S && deer->answers_s <= 0) || far_m > ATTENDS_M ||
                         deer->bored_s > 0 || deer->gait.lies > 0)) {
        return false;
    }
    if (!is_with_her) {
        deer_change_to(herd, deer, DEER_ATTENDS);
    }
    deer->faces_rad = atan2f(way.y, way.x);
    deer->feared_m = vec2_add(at_of(deer), way); /* what it looks at */
    /* it comes nearer only to her who stands still */
    deer->goal_m = herd->still_s > 1.8f * STILL_S ? deer->feared_m : at_of(deer);
    if (deer->mood == DEER_BOWS) {
        if (deer->mood_s > deer->until_s) {
            deer_change_to(herd, deer, DEER_ATTENDS);
        }
        return true;
    }
    if (deer->answers_s > 0) {
        const float gap = remainderf(deer->faces_rad - deer->walker.heading_rad, TAU_F);
        deer->mood_s = 0; /* it does not lose interest now */
        deer->answers_s = fmaxf(deer->answers_s - around->dt_s, 1e-3f);
        if (deer->answers_s <= 1e-3f && fabsf(gap) < 0.3f && deer->walker.speed_mps < 0.05f) {
            deer->answers_s = 0;
            deer_change_to(herd, deer, DEER_BOWS);
        }
        return true;
    }
    if (deer->mood_s > deer->until_s || far_m > FORGETS_HER_M) {
        deer->bored_s = BORED_S;
        deer_change_to(herd, deer, DEER_GRAZES);
    }
    return true;
}
