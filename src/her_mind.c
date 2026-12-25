#include "her_mind.h"

#include <string.h>

#include "fnv.h"

#define SEES_LATE 12      /* steps: 0.2 s, about the least of a human */
#define KEEPS_OFF_M 0.28f /* so far out of his reach she waits */
#define THREAT_FROM_M 0.60f
#define ANSWERS_S 0.10f /* before his cut begins her blade sets out */
#define FAILS 0.10f     /* sometimes she does nothing in time */
#define PARRIES 0.62f
#define ASIDE_MPS 1.7f
#define COUNTER_FROM_M 0.34f
#define WALKS_MPS 1.1f

static int32_t whom(const HerMind *mind, const Fight *fight, int32_t who);
static void answer(HerMind *mind, const Fighter *her, const Seen *his, Vec2 way, float far_m,
                   float his_reach_m, FighterWish *wish);
static FighterMove cut_into(HerMind *mind, const Seen *his);

void her_mind_begin(HerMind *mind, uint32_t seed) {
    memset(mind, 0, sizeof *mind);
    rng_seed(&mind->rng, seed);
    mind->at = -1;
    mind->patient_s = 5;
    mind->turns_s = 2;
}

static const Seen *seen_of(const HerMind *mind, int32_t of) {
    const int32_t late = mind->now < SEES_LATE ? mind->now : SEES_LATE;
    return &mind->seen[(mind->now - late) % HER_MIND_SEES][of];
}

void her_mind_step(HerMind *mind, const Fight *fight, int32_t who, FighterWish *wish, float dt_s) {
    const Fighter *her = &fight->all[who];
    mind->now++;
    for (int32_t i = 0; i < fight->count; i++) {
        const Fighter *f = &fight->all[i];
        mind->seen[mind->now % HER_MIND_SEES][i] =
            (Seen){ f->hips, f->move, f->phase, f->phase_long_s - f->phase_s, f->fell };
    }
    *wish = (FighterWish){ .at = -1, .face_rad = her->face_rad };
    const int32_t at = whom(mind, fight, who);
    if (at != mind->at) {
        mind->at = at;
        mind->answer = ANSWER_NONE;
    }
    if (at < 0 || her->fell) {
        return;
    }
    wish->at = at;
    wish->posture = mind->posture;
    const Seen *his = seen_of(mind, at);
    const Vec2 off = { his->hips.x - her->hips.x, his->hips.y - her->hips.y };
    const Vec2 way = vec2_norm(off), left = { -way.y, way.x };
    const float far_m = vec2_len(off), his_reach_m = fighter_reach_m(&fight->all[at]);
    const bool threatens =
        (his->phase == PHASE_WIND_UP || his->phase == PHASE_CUT) && his->move != MOVE_PARRY;
    if (threatens && far_m < his_reach_m + THREAT_FROM_M) {
        answer(mind, her, his, way, far_m, his_reach_m, wish);
        return;
    }
    mind->answer = ANSWER_NONE;
    mind->turns_s -= dt_s;
    if (mind->turns_s <= 0) {
        mind->turns_s = rng_range(&mind->rng, 1.5f, 4);
        /* mostly she stands and looks; now and then a few steps round him */
        const float dice = rng_unit(&mind->rng);
        mind->circles = dice < 0.65f ? 0 : dice < 0.82f ? -0.30f : 0.30f;
        mind->posture = rng_unit(&mind->rng) < 0.6f ? POSTURE_MIDDLE : POSTURE_LOW;
    }
    const float wants_m = his_reach_m + KEEPS_OFF_M, lacks_m = far_m - wants_m;
    /* small corrections are not worth a step */
    const float goes = fabsf(lacks_m) < 0.12f ? 0 : clampf(lacks_m * 2.2f, -WALKS_MPS, WALKS_MPS);
    wish->go_mps = vec2_add(vec2_scale(way, goes), vec2_scale(left, mind->circles));
    const bool open = his->phase == PHASE_REELS || his->phase == PHASE_THROUGH ||
                      (his->phase == PHASE_RECOVER && his->left_s > 0.12f);
    const float own_reach_m = fighter_reach_m(her);
    if (!fighter_is_free(her) || his->fell) {
        return;
    }
    mind->patient_s -= dt_s;
    if (open && far_m < own_reach_m + COUNTER_FROM_M) {
        wish->move = cut_into(mind, his);
        wish->hurry = 1;
    } else if (mind->patient_s <= 0 && far_m < own_reach_m + COUNTER_FROM_M &&
               his->phase == PHASE_GUARD) {
        wish->move = cut_into(mind, his);
        wish->hurry = 0.6f;
    }
    if (wish->move != MOVE_NONE) {
        mind->patient_s = rng_range(&mind->rng, 4, 9);
        wish->go_mps = vec2_scale(way, 0.8f);
    }
}

/* who threatens her, else the nearest who stands */
static int32_t whom(const HerMind *mind, const Fight *fight, int32_t who) {
    int32_t best = -1;
    float best_m = 1e9f;
    for (int32_t i = 0; i < fight->count; i++) {
        const Seen *his = seen_of(mind, i);
        if (i == who || his->fell) {
            continue;
        }
        const Vec3 *hers = &fight->all[who].hips;
        float far_m = hypotf(his->hips.x - hers->x, his->hips.y - hers->y);
        far_m -= i == mind->at ? 0.4f : 0; /* she does not turn from one to the other for nothing */
        far_m -= his->phase == PHASE_WIND_UP || his->phase == PHASE_CUT ? 1.0f : 0;
        if (far_m < best_m) {
            best_m = far_m;
            best = i;
        }
    }
    return best;
}

static void answer(HerMind *mind, const Fighter *her, const Seen *his, Vec2 way, float far_m,
                   float his_reach_m, FighterWish *wish) {
    const Vec2 left = { -way.y, way.x };
    if (mind->answer == ANSWER_NONE) {
        const float dice = rng_unit(&mind->rng);
        mind->answer = dice < PARRIES || far_m < his_reach_m - 0.25f ? ANSWER_PARRY
                       : dice < 1 - FAILS                            ? ANSWER_ASIDE
                                                                     : ANSWER_BACK;
        /* out of the way his blade takes: it comes down to his left, her right, after a cut from
         * his right */
        const bool to_his_left = his->move != MOVE_CUT_LEFT;
        mind->aside = to_his_left ? 1.0f : -1.0f;
    }
    wish->hurry = 1;
    const float late_s = (float)SEES_LATE * SIM_DT_S;
    const float comes_s = his->phase == PHASE_WIND_UP ? his->left_s - late_s : -1;
    switch (mind->answer) {
    case ANSWER_PARRY:
        if (comes_s < ANSWERS_S && her->phase != PHASE_CUT) {
            wish->move = MOVE_PARRY;
            wish->breaks_off = her->phase == PHASE_WIND_UP && her->move != MOVE_PARRY;
        }
        break;
    case ANSWER_ASIDE:
        wish->breaks_off = her->phase == PHASE_WIND_UP;
        wish->go_mps = vec2_add(vec2_scale(left, ASIDE_MPS * mind->aside), vec2_scale(way, 0.3f));
        break;
    default:
        wish->breaks_off = her->phase == PHASE_WIND_UP;
        wish->go_mps = vec2_scale(way, -1.5f);
        break;
    }
}

/* where his blade is not */
static FighterMove cut_into(HerMind *mind, const Seen *his) {
    const float dice = rng_unit(&mind->rng);
    if (his->move == MOVE_CUT_RIGHT) {
        return dice < 0.6f ? MOVE_CUT_RIGHT : MOVE_CUT_DOWN;
    }
    if (his->move == MOVE_CUT_LEFT) {
        return dice < 0.6f ? MOVE_CUT_LEFT : MOVE_CUT_ACROSS;
    }
    return dice < 0.3f   ? MOVE_CUT_RIGHT
           : dice < 0.5f ? MOVE_CUT_LEFT
           : dice < 0.7f ? MOVE_CUT_DOWN
           : dice < 0.9f ? MOVE_CUT_ACROSS
                         : MOVE_CUT_RISING;
}

uint32_t her_mind_hash(const HerMind *mind) {
    const int32_t state[] = { mind->now, mind->at, (int32_t)mind->answer };
    const float moods[] = { mind->aside, mind->patient_s, mind->turns_s, mind->circles };
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, state, sizeof state);
    hash = fnv1a_bytes(hash, moods, sizeof moods);
    return fnv1a_bytes(hash, &mind->rng.state, sizeof mind->rng.state);
}
