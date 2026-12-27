#include "fight_tale.h"

#include <string.h>

#include "fight_telling.h"
#include "hash.h"
#include "hero_hat.h"
#include "hero_sword.h"

/* where they come from, and how much that differs from fight to fight */
#define COME_FROM_M 7.6f
#define DIFFERS_M 0.35f
#define FIRM 3 /* against hers of 1 */
/* her */
#define HER_KG 54
#define HER_HILT_M 0.26f
#define CLEARS_M 0.12f /* her sword on its way, past her own knee */
#define BREATH_S 4.2f
#define BREATH_GUARD_M 0.006f
#define BREATH_AHEAD 0.007f
#define BREATH_DOWN_M 0.004f

static FighterMake her_make(void);
static FighterMake his_make(BanditKind kind);
static float differs(const Fight *fight, int32_t kind, int32_t what);
static MovePose held_now(const FightTale *tale);
static float breath_of(uint32_t step, float dt_s);
static void breathe(MovePose *pose, float breath);

void fight_tale_begin(FightTale *tale, Fight *fight, const Terrain *terrain, Vec2 place, Vec2 way) {
    static const float ASIDE_M[BANDIT_KINDS] = { 2.0f, 0, -2.0f },
                       LATER_M[BANDIT_KINDS] = { 0.8f, 0, 0.5f };
    const float from_rad = atan2f(way.y, way.x);
    const FighterMake her = her_make();
    memset(tale, 0, sizeof *tale);
    tale->place = place;
    tale->way = vec2_norm(way);
    tale->dash_s = -1;
    const Vec2 left = { -tale->way.y, tale->way.x };
    tale->of[TALE_SHE] = fight_add(fight, &her, terrain, place, from_rad);
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        const FighterMake his = his_make((BanditKind)kind);
        const Vec2 ahead =
            tale_beside_her(tale, COME_FROM_M + LATER_M[kind] + differs(fight, kind, 0), 0);
        const Vec2 at = vec2_add(ahead, vec2_scale(left, ASIDE_M[kind] + differs(fight, kind, 1)));
        tale->of[kind] = fight_add(fight, &his, terrain, at, from_rad + PI_F);
    }
    tale->held = tale->holds = TALE_AT_REST;
    tale->hold_long_s = 1;
    tale->hold_s = 1;
}

static FighterMake her_make(void) {
    return (FighterMake){ .build = HER_BUILD,
                          .body_kg = HER_KG,
                          .blade_m = BLADE_M,
                          .hilt_m = HER_HILT_M,
                          .sword_kg = SWORD_MASS_KG,
                          .strength = 1,
                          .quick = 1,
                          .firm = 1,
                          .hat_radius_m = HAT_RADIUS_M,
                          .hat_apex_m = HAT_APEX_M,
                          .legend = true };
}

static FighterMake his_make(BanditKind kind) {
    static const float KG[BANDIT_KINDS] = { 70, 98, 60 },
                       SWORD_KG[BANDIT_KINDS] = { 1.1f, 2.1f, 0.8f },
                       STRONG[BANDIT_KINDS] = { 1.1f, 1.7f, 1 },
                       QUICK[BANDIT_KINDS] = { 1, 0.78f, 1.2f };
    return (FighterMake){ .build = bandit_build(kind),
                          .body_kg = KG[kind],
                          .blade_m = bandit_blade_m(kind),
                          .hilt_m = bandit_hilt_m(kind),
                          .sword_kg = SWORD_KG[kind],
                          .strength = STRONG[kind],
                          .quick = QUICK[kind],
                          .firm = FIRM };
}

/* small things vary with the seed, never the story */
static float differs(const Fight *fight, int32_t kind, int32_t what) {
    return DIFFERS_M * (2 * hash_unit(kind, what, fight->seed) - 1);
}

void fight_tale_step(FightTale *tale, Fight *fight, const Terrain *terrain, FighterWish wish[],
                     float dt_s) {
    static void (*const TELL[BEAT_COUNT])(const Telling *) = {
        [BEAT_THEY_COME] = tale_they_come,
        [BEAT_HE_RUSHES] = tale_he_rushes,
        [BEAT_STOPPED] = tale_stopped,
        [BEAT_THROWN] = tale_thrown,
        [BEAT_STILL] = tale_still,
        [BEAT_BOTH_COME] = tale_both_come,
        [BEAT_GONE] = tale_gone,
        [BEAT_BEHIND_THEM] = tale_behind_them,
        [BEAT_GATHER] = tale_gather,
        [BEAT_ALL_COME] = tale_all_come,
        [BEAT_ALL_ON_HER] = tale_all_on_her,
        [BEAT_THEY_LIE] = tale_they_lie,
        [BEAT_THEY_RISE] = tale_they_rise,
        [BEAT_LAST_RUSH] = tale_last_rush,
        [BEAT_LEAP] = tale_leap,
        [BEAT_LANDED] = tale_landed,
        [BEAT_WIPES] = tale_wipes,
        [BEAT_SHEATHES] = tale_sheathes,
        [BEAT_ALL_FALL] = tale_all_fall,
    };
    const Telling t = { fight, tale, wish, terrain, dt_s };
    tale->sign = (TaleSign){ .kind = SIGN_NONE };
    tale->beat_s += dt_s;
    tale->hold_s += dt_s;
    for (int32_t i = 0; i < fight->count; i++) {
        wish[i] = (FighterWish){ .at = tale->of[TALE_SHE] };
    }
    FighterWish *hers = tale_wish(&t, TALE_SHE);
    *hers = (FighterWish){ .at = -1, .face_rad = tale_her(&t)->face_rad };
    if (tale->beat > BEAT_STOPPED && tale->beat <= BEAT_GATHER) {
        tale_first_man_returns(&t);
    }
    TELL[tale->beat](&t);
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        tale_wish(&t, kind)->slow = tale->slow;
    }
    hers->poses = hers->one_hand = true;
    hers->pose = held_now(tale);
    breathe(&hers->pose, breath_of(fight->step, dt_s));
}

static MovePose held_now(const FightTale *tale) { /* sets out at once and comes to rest softly */
    const float t = clampf(tale->hold_s / fmaxf(tale->hold_long_s, 1e-4f), 0, 1), left = 1 - t;
    const bool calm = tale->beat >= BEAT_LEAP; /* there she sets out softly as well */
    const float share = calm ? t * t * (3 - 2 * t) : 1 - left * left * left;
    MovePose pose = move_between(&tale->held, &tale->holds, share);
    pose.guard.x += CLEARS_M * sinf(PI_F * share);
    return pose;
}

static float breath_of(uint32_t step, float dt_s) { /* -1 out .. 1 in */
    return sinf(TAU_F * (float)step * dt_s / BREATH_S);
}

static void breathe(MovePose *pose, float breath) { /* and her weight goes with it */
    pose->guard.z += BREATH_GUARD_M * breath;
    pose->ahead += BREATH_AHEAD * breath;
    pose->down_m += BREATH_DOWN_M * (1 - breath);
}
