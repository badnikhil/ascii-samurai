#include "deer_parts.h"

#define FORGETS_S 2.0f
#define ALARM_PER_NOTICED (1.43f * DEER_WARINESS * DEER_WARINESS) /* one who walks: see deer.md */
#define HALF_VIEW_RAD 2.6f /* eyes at the sides of the head: only straight behind it is blind */
#define GRAZING_ATTENTION 0.35f
#define EYE_UP 1.25f /* over the ground, of the withers, with the head up */
#define NIGHT_EYES 0.7f
#define SWORD_LOUD_M 38.0f
#define ARMED_MPS (3.5f * SENSE_WALK_MPS) /* a drawn sword counts as if she came on as fast */
#define STRIKE_LOUD_M 75.0f /* steel on wood or stone */
#define BLOW_LOUD_M_PER_ROOT_J 7.0f
#define BLOW_LASTS_S 0.5f /* a sudden noise counts as if it went on so long */
#define FEARS_FIRE_M 12.0f
#define SMOKE_SMELLS 40.0f /* times as strong as a person, for one cell in full flames */
#define SEES_OTHERS_M 35.0f
#define CATCHES_FOR_S 1.6f  /* only as it begins: else they would keep each other afraid */
#define FLIGHT_CATCHES 4.5f /* 1/s: what the sight of one that flees does to the others */
#define LEAVING_CATCHES 0.7f
#define WATCHING_CATCHES 0.35f

/* the day of a herd that nothing disturbs */
#define PASTURE_M 11.0f /* round home */
#define PLACE_M 4.5f    /* of each in the herd round its middle */
#define CALM_AGAIN_S 22.0f
#define ARRIVES_M 5.0f
#define FLIGHT_MOST_S 14.0f
#define NEAR_HERD_M 9.0f
#define AT_WATER_M 2.5f
#define HEEDS_BELL_AT 0.45f /* they look up, and do not leave */
#define FRIGHT_LEAVES 0.5f /* of their trust */

static void notice(const Moment *now, Deer *deer, int32_t self);
static void notice_her(const Moment *now, Deer *deer, const Watcher *who, Vec2 wind_mps);
static void notice_blows(const Moment *now, Deer *deer, const Watcher *who, Vec2 wind_mps);
static void notice_fire(const Moment *now, Deer *deer, const Watcher *who, Vec2 wind_mps);
static void notice_others(const Moment *now, Deer *deer, int32_t self);
static void live_on(DeerHerd *herd, const Moment *now);
static void decide(const Moment *now, Deer *deer, int32_t self);
static Vec2 middle_of(const DeerHerd *herd);
static Vec2 choose_refuge(const Moment *now, Vec2 from_m, Vec2 feared_m);

static bool is_afraid(DeerMood mood) {
    return mood == DEER_WATCHES || mood == DEER_LEAVES || mood == DEER_FLEES;
}

static bool has_head_up(DeerMood mood) {
    return mood != DEER_GRAZES && mood != DEER_DRINKS;
}

void deer_mind_step(const Moment *now) {
    DeerHerd *herd = now->herd;
    deer_know_her(now);
    for (int32_t i = 0; i < herd->count; i++) {
        notice(now, &herd->deer[i], i);
    }
    live_on(herd, now);
    for (int32_t i = 0; i < herd->count; i++) {
        decide(now, &herd->deer[i], i);
    }
}

/* ---- noticing ---- */

static void notice(const Moment *now, Deer *deer, int32_t self) {
    const DeerSurroundings *around = now->around;
    const Vec2 at = at_of(deer);
    const float eye_m = EYE_UP * DEER_BUILD[deer->kind].shoulder_m;
    const Watcher who = { .eye_m = { at.x, at.y, deer->body.pos.z + eye_m },
                          .facing_rad = deer->walker.heading_rad + deer->gait.look.at,
                          .half_view_rad = HALF_VIEW_RAD,
                          .attention = has_head_up(deer->mood) ? 1 : GRAZING_ATTENTION,
                          .light = lerpf(NIGHT_EYES, 1, around->daylight),
                          .terrain = around->land.terrain,
                          .colliders = around->colliders };
    const float k = wind_height_factor(eye_m, WIND_ROUGHNESS_SHORT_GRASS_M);
    const Vec2 wind_mps = vec2_scale(wind_at_ref(around->wind, at.x, at.y), k);
    deer->alarm *= expf(-around->dt_s / FORGETS_S);
    if (around->her) {
        notice_her(now, deer, &who, wind_mps);
    }
    notice_blows(now, deer, &who, wind_mps);
    if (around->flames.grass && flames_any(&around->flames)) {
        notice_fire(now, deer, &who, wind_mps);
    }
    notice_others(now, deer, self);
    deer->alarm = fminf(deer->alarm, DEER_ALARM_MOST);
}

static void notice_her(const Moment *now, Deer *deer, const Watcher *who, Vec2 wind_mps) {
    const DeerSurroundings *around = now->around;
    const Entity *her = around->her;
    const Vec2 vel = { her->vel.x, her->vel.y };
    Stimulus she = { .at_m = { her->pos.x, her->pos.y, her->pos.z + 0.6f * her->height_m },
                     .vel_mps = vel,
                     .loud_m = her->grounded ? footsteps_loud_m(vec2_len(vel)) : 0,
                     .smells = true };
    if (around->she_is_armed) { /* what gleams in her hand */
        she.vel_mps = (Vec2){ vel.x + ARMED_MPS, vel.y };
    }
    if (around->she_cuts) {
        she.loud_m = fmaxf(she.loud_m, SWORD_LOUD_M);
        she.vel_mps = (Vec2){ vel.x + 2 * SENSE_WALK_MPS, vel.y }; /* arms and steel */
    }
    if (around->she_strikes) {
        she.loud_m = STRIKE_LOUD_M;
    }
    const float noticed = sense_sight(who, &she) + sense_hearing(who, &she, wind_mps) +
                          sense_smell(who, &she, wind_mps);
    const float lasts_s = around->she_strikes ? BLOW_LASTS_S : around->dt_s;
    const float more = ALARM_PER_NOTICED * deer->shy * noticed * lasts_s *
                       (1 - deer_familiar(now, deer));
    deer->alarm += more;
    if (more > 0.02f * around->dt_s) {
        deer->feared_m = (Vec2){ her->pos.x, her->pos.y };
    }
}

/* the stones that came down in the last step */
static void notice_blows(const Moment *now, Deer *deer, const Watcher *who, Vec2 wind_mps) {
    for (int32_t i = 0; i < now->bodies->impact_count; i++) {
        const GroundImpact *blow = &now->bodies->impacts[i];
        const Stimulus noise = { .at_m = blow->pos,
                                 .loud_m = BLOW_LOUD_M_PER_ROOT_J * sqrtf(blow->energy_j) };
        const float noticed = sense_hearing(who, &noise, wind_mps);
        deer->alarm += ALARM_PER_NOTICED * deer->shy * noticed * BLOW_LASTS_S;
        if (noticed > SENSE_CLEAR) {
            deer->feared_m = (Vec2){ blow->pos.x, blow->pos.y };
        }
    }
}

/* Flames that are near put it to flight at once, smoke in the wind soon. */
static void notice_fire(const Moment *now, Deer *deer, const Watcher *who, Vec2 wind_mps) {
    const Flames *flames = &now->around->flames;
    const Vec2 off = flames_way_off(flames, at_of(deer), FEARS_FIRE_M);
    if (vec2_len(off) > 0) {
        deer->alarm = DEER_ALARM_MOST;
        deer->feared_m = vec2_sub(at_of(deer), off);
        return;
    }
    const Vec2 fire = flames->grass->middle_m;
    const Stimulus smoke = { .at_m = { fire.x, fire.y, who->eye_m.z }, .smells = true };
    const float smelt =
        SMOKE_SMELLS * sqrtf(flames->grass->flames) * sense_smell(who, &smoke, wind_mps);
    if (smelt > SENSE_CLEAR) {
        deer->alarm += ALARM_PER_NOTICED * deer->shy * smelt * now->around->dt_s;
        deer->feared_m = fire;
    }
}

static void notice_others(const Moment *now, Deer *deer, int32_t self) {
    const float minds = 1 - deer_familiar(now, deer); /* who trusts her sees no reason to run */
    const float dt_s = minds * now->around->dt_s;
    for (int32_t i = 0; i < now->herd->count; i++) {
        const float far_m = vec2_len(vec2_sub(now->seen.at_m[i], at_of(deer)));
        const DeerMood mood = now->seen.mood[i];
        if (i == self || far_m > SEES_OTHERS_M || !is_afraid(mood) ||
            now->seen.mood_s[i] > CATCHES_FOR_S || deer->mood == DEER_FLEES) {
            continue;
        }
        const float most = mood == DEER_FLEES    ? DEER_ALARM_MOST
                           : mood == DEER_LEAVES ? 0.9f * DEER_FLEES_AT
                                                 : 0.8f * DEER_LEAVES_AT;
        const float per_s = mood == DEER_FLEES    ? FLIGHT_CATCHES
                            : mood == DEER_LEAVES ? LEAVING_CATCHES
                                                  : WATCHING_CATCHES;
        if (deer->alarm < most) {
            if (deer->alarm < DEER_LOOKS_UP_AT) {
                deer->feared_m = now->seen.feared_m[i];
            }
            deer->alarm = fminf(deer->alarm + per_s * deer->shy * dt_s, most);
        }
    }
}

/* ---- deciding ---- */

/* what they do as a herd */
static void live_on(DeerHerd *herd, const Moment *now) {
    const float dt_s = now->around->dt_s;
    bool all_calm = true, has_watch = false;
    int32_t longest = -1;
    for (int32_t i = 0; i < herd->count; i++) {
        const Deer *deer = &herd->deer[i];
        all_calm = all_calm && !is_afraid(deer->mood) && deer->mood != DEER_LOOKS_BACK;
        has_watch = has_watch || has_head_up(deer->mood);
        if (deer->mood == DEER_GRAZES && deer->kind != DEER_FAWN &&
            (longest < 0 || deer->mood_s > herd->deer[longest].mood_s)) {
            longest = i;
        }
    }
    if (!has_watch && longest >= 0) {
        deer_change_to(herd, &herd->deer[longest], DEER_LISTENS);
    }
    herd->calm_s = all_calm ? herd->calm_s + dt_s : 0;
    const HerdHour hour = deer_hour_at(herd, now->around);
    if (hour != herd->hour) { /* one after the other they see to it */
        herd->hour = hour;
        for (int32_t i = 0; i < herd->count; i++) {
            Deer *deer = &herd->deer[i];
            deer->until_s = fminf(deer->until_s, deer->mood_s + rng_range(&herd->rng, 0, 9));
        }
    }
    herd->pasture_s -= all_calm ? dt_s : 0;
    if (herd->is_away ? herd->calm_s < CALM_AGAIN_S : herd->pasture_s > 0) {
        return;
    }
    const WayAhead way = { now->around->land.terrain, now->around->colliders, 0.6f, 0.4f, 0, 0.2f,
                           false, 0 };
    for (int32_t i = 0; i < 8; i++) {
        const Vec2 out = vec2_rot((Vec2){ PASTURE_M * sqrtf(rng_unit(&herd->rng)), 0 },
                                  rng_range(&herd->rng, -PI_F, PI_F));
        const Vec2 to = vec2_add(herd->home_m, out);
        if (biomes_at(now->around->land.biomes, to.x, to.y) == BIOME_MEADOW &&
            way_is_free(&way, to, (Vec2){ 1, 0 }, 1)) {
            herd->pasture_m = to;
            break;
        }
    }
    herd->pasture_s = rng_range(&herd->rng, 40, 90);
    herd->is_away = false;
}

void deer_change_to(DeerHerd *herd, Deer *deer, DeerMood mood) {
    Rng *rng = &herd->rng;
    deer->mood = mood;
    deer->mood_s = 0;
    deer->until_s = mood == DEER_GRAZES    ? rng_range(rng, 9, 24)
                    : mood == DEER_LISTENS ? rng_range(rng, 2.5f, 6)
                    : mood == DEER_WALKS   ? 25
                    : mood == DEER_FLEES   ? FLIGHT_MOST_S
                    : mood == DEER_DRINKS  ? rng_range(rng, 14, 26)
                    : mood == DEER_LIES    ? rng_range(rng, 45, 100)
                    : mood == DEER_BOWS    ? DEER_BOW_S
                    : mood == DEER_ATTENDS ? 25
                                           : rng_range(rng, 6, 12);
    if (mood == DEER_LISTENS) {
        deer->look_rad = rng_range(rng, -1.3f, 1.3f);
    }
    if (mood == DEER_FLEES) {
        deer->leap_s = rng_range(rng, 0, 0.5f);
    }
}

static void decide(const Moment *now, Deer *deer, int32_t self) {
    DeerHerd *herd = now->herd;
    const Vec2 at = at_of(deer);
    const bool drinks = herd->hour == HERD_DRINKS && !herd->is_away;
    const Vec2 place =
        drinks ? herd->drink[self].at_m : deer_place_in_herd(herd, herd->pasture_m, self);
    deer->mood_s += now->around->dt_s;
    const bool is_over = deer->mood_s > deer->until_s;
    if (deer->alarm > DEER_FLEES_AT && deer->mood != DEER_FLEES) {
        bool is_first = true;
        for (int32_t i = 0; i < herd->count; i++) {
            is_first = is_first && herd->deer[i].mood != DEER_FLEES;
        }
        if (is_first) {
            herd->refuge_m = choose_refuge(now, middle_of(herd), deer->feared_m);
            herd->is_away = true;
            herd->trust *= FRIGHT_LEAVES;
            herd->calls++;
            herd->caller = self;
        }
        deer_change_to(herd, deer, DEER_FLEES);
        return;
    }
    switch (deer->mood) {
    case DEER_FLEES:
        deer->goal_m = deer_place_in_herd(herd, herd->refuge_m, self);
        if (is_over || vec2_len(vec2_sub(deer->goal_m, at)) < ARRIVES_M) {
            deer->alarm = fminf(deer->alarm, 0.9f * DEER_LEAVES_AT);
            deer_change_to(herd, deer, DEER_LOOKS_BACK);
        }
        return;
    case DEER_LEAVES:
        if (deer->alarm < DEER_LOOKS_UP_AT) {
            deer_change_to(herd, deer, DEER_WATCHES);
        }
        return;
    default: break;
    }
    if (deer->alarm > DEER_LEAVES_AT) {
        deer_change_to(herd, deer, DEER_LEAVES);
    } else if (deer->alarm > DEER_LOOKS_UP_AT) {
        if (deer->mood != DEER_WATCHES && deer->mood != DEER_LOOKS_BACK) {
            deer_change_to(herd, deer, DEER_WATCHES);
        }
        deer->mood_s = fminf(deer->mood_s, deer->until_s - 3); /* it stays so after the last sign */
    } else if (deer_tame_decides(now, deer)) {
        return;
    } else if (is_over) {
        const Vec2 off = vec2_sub(herd->is_away ? herd->refuge_m : place, at);
        const bool is_far = vec2_len(off) > (herd->is_away ? NEAR_HERD_M
                                                       : drinks ? AT_WATER_M : FAR_FROM_PLACE_M);
        /* the stag stays on his legs */
        const bool rests = herd->hour == HERD_RESTS && !herd->is_away && deer->kind != DEER_STAG;
        const bool has_looked = deer->mood != DEER_GRAZES && deer->mood != DEER_DRINKS;
        deer_change_to(herd, deer,
                       !has_looked ? DEER_LISTENS
                       : is_far    ? DEER_WALKS
                       : drinks    ? DEER_DRINKS
                       : rests     ? DEER_LIES
                                   : DEER_GRAZES);
        deer->goal_m = place;
        deer->faces_rad = herd->drink[self].heading_rad;
    }
    if (deer->mood == DEER_WALKS) {
        deer->goal_m = herd->is_away ? deer_place_in_herd(herd, herd->refuge_m, self) : place;
        if (vec2_len(vec2_sub(deer->goal_m, at)) < 1.0f) {
            deer_change_to(herd, deer, drinks ? DEER_DRINKS : DEER_GRAZES);
            deer->faces_rad = herd->drink[self].heading_rad;
        }
    }
}

/* each has its own, the fawn beside the first hind; it drifts as slowly as they graze */
Vec2 deer_place_in_herd(const DeerHerd *herd, Vec2 middle_m, int32_t self) {
    const float golden_rad = 2.39996f;
    const bool is_fawn = herd->deer[self].kind == DEER_FAWN;
    const float turn = is_fawn ? 0.5f : (float)self * golden_rad;
    const float far_m = is_fawn ? 1.3f : self == 0 ? 0 : PLACE_M * sqrtf((float)self / 4);
    return vec2_add(middle_m, vec2_rot((Vec2){ far_m, 0 }, turn));
}

static Vec2 middle_of(const DeerHerd *herd) {
    Vec2 sum = { 0, 0 };
    for (int32_t i = 0; i < herd->count; i++) {
        sum = vec2_add(sum, at_of(&herd->deer[i]));
    }
    return vec2_scale(sum, 1.0f / (float)herd->count);
}

/* away from what they fear, on dry and easy ground, rather into the wood and not too far from home
 */
static Vec2 choose_refuge(const Moment *now, Vec2 from_m, Vec2 feared_m) {
    const DeerSurroundings *around = now->around;
    const WayAhead way = { around->land.terrain, NULL, 3, STEEPEST, 0, 0, false, 0 };
    const Vec2 away = vec2_norm(vec2_sub(from_m, feared_m));
    Vec2 best_m = from_m;
    float best = -1e9f;
    for (int32_t i = 0; i < 48; i++) {
        const float turn = TAU_F * (float)(i % 16) / 16;
        const float far_m = SAFE_M * (1 - 0.3f * (float)(i / 16));
        const Vec2 along = { cosf(turn), sinf(turn) };
        const Vec2 to = vec2_add(from_m, vec2_scale(along, far_m));
        const bool is_wood = biomes_at(around->land.biomes, to.x, to.y) == BIOME_FOREST;
        const float home_m = vec2_len(vec2_sub(to, now->herd->home_m));
        const float score = 2.0f * vec2_dot(along, away) + 0.5f * is_wood + 0.01f * far_m -
                            0.02f * fmaxf(home_m - 1.5f * SAFE_M, 0) -
                            4.0f * !way_is_free(&way, from_m, along, far_m);
        if (score > best) {
            best = score;
            best_m = to;
        }
    }
    return best_m;
}

void deer_hear_bell(DeerHerd *herd, Vec2 at_m, float was_m, float far_m) {
    for (int32_t i = 0; i < herd->count; i++) {
        Deer *deer = &herd->deer[i];
        const float off_m = vec2_len(vec2_sub(at_m, at_of(deer)));
        if (off_m >= was_m && off_m < far_m && deer->alarm < HEEDS_BELL_AT) {
            deer->alarm = HEEDS_BELL_AT;
            deer->feared_m = at_m;
        }
    }
}

float deer_daylight(float ground_lux) { /* from a full moon, 0.1 lx, to a dark day */
    return clampf((log10f(fmaxf(ground_lux, 1e-4f)) + 1) / 4, 0, 1);
}
