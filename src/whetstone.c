#include "whetstone.h"

#include <math.h>

#include "fnv.h"
#include "hash.h"
#include "physics_constants.h"

#define STROKE_PER_S 1.75f /* ways of her arm: a whole stroke takes some 1.3 s */
#define HURRIES 2.1f       /* with the run key */
#define HAND_PER_S2 9.0f
/* where the blade goes over the stone while her arm goes one way: along itself, and on the stone */
#define RUBS_M_PER_WAY 0.150f
#define FLOWS_IN_S 0.22f /* so long until a stroke runs */
#define FLOWS_FROM_PER_S 0.6f

#define TILT_RADPS 0.15f
#define TILT_LEAST_RAD 0.03f
#define TILT_MOST_RAD 0.62f
#define TILT_GOOD_RAD 0.045f /* so far off it is as good as right ... */
#define TILT_LOST_RAD 0.150f /* ... and so far off nothing of the edge is ground */
#define TILT_SCRAPES_RAD 0.10f /* steeper by that much the edge digs in */
#define DRIFT_RADPS 0.045f     /* of her hand, at the most: 3 degrees in a stroke */
#define LOOK_RADPS 0.55f
#define LOOK_MOST_RAD 0.60f

/* TASTE, like how fast steel is lost at all: five good strokes a side take a grey blade most of the
 * way to a keen one; a true polisher works for days */
#define GRINDS_PER_M 1.10f
#define SCRATCHES_PER_M 0.35f

#define DRIES_IN_S 75.0f
#define STROKE_DRIES 0.080f /* of its water a metre carries off */
#define SLURRY_PER_M 0.90f
#define POURS_FROM_S 2.05f /* of WHET_WETS; whet_pose.c has the ladle there */
#define POURS_TO_S 2.75f
#define POURS_FROM_M ((Vec3){ 0.620f, 0.000f, 0.250f })

#define DROP_LASTS_S 2.0f

static void take_keys(Whetstone *whet, const Input *in);
static void begin(Whetstone *whet, WhetDoing doing);
static void grind(Whetstone *whet, const Input *in, BladeEdge *edge, float dt_s);
static void look_along(Whetstone *whet, const Input *in, float dt_s);
static void rub(Whetstone *whet, BladeEdge *edge, float dt_s);
static void count_stroke(Whetstone *whet);
static void run_water(Whetstone *whet, float dt_s);
static void let_drop(Whetstone *whet, Vec3 at, Vec3 mps);
static float any(const Whetstone *whet, int32_t nth);

void whetstone_begin(Whetstone *whet, Vec3 at, float heading_rad, float water_m, uint32_t seed) {
    *whet = (Whetstone){ .doing = WHET_KNEELS,
                         .at = at,
                         .heading_rad = heading_rad,
                         .water_m = water_m,
                         .along = -1,
                         .stroke_from = -1,
                         .tilt_rad = WHET_GOOD_RAD,
                         .seed = seed };
    for (int32_t i = 0; i < WHET_DROPS; i++) {
        whet->drop[i].age_s = -1;
    }
}

float whetstone_lasts_s(WhetDoing doing) {
    switch (doing) {
    case WHET_KNEELS: return 1.75f; /* as hero_kneel.c goes down */
    case WHET_SETS: return 2.2f;
    case WHET_WETS: return 3.7f;
    case WHET_DRAWS: return 2.8f;
    case WHET_TURNS: return 1.1f;
    case WHET_SHEATHES: return 2.8f;
    case WHET_PACKS: return 2.0f;
    case WHET_RISES: return 1.55f; /* and up */
    default: return INFINITY;
    }
}

Vec3 whetstone_place(const Whetstone *whet, Vec3 at) {
    const Vec2 over = vec2_rot((Vec2){ at.x, at.y }, whet->heading_rad);
    return vec3_add(whet->at, (Vec3){ over.x, over.y, at.z });
}

void whetstone_step(Whetstone *whet, const Input *in, BladeEdge *edge, float dt_s) {
    whet->rubs_mps = whet->scratches = 0;
    whet->pours = false;
    whet->landed = (WhetLanded){ 0 };
    if (!whetstone_runs(whet)) {
        return;
    }
    whet->doing_s += dt_s;
    whet->wants_up |= in->pressed[ACT_SIT] && whet->doing != WHET_KNEELS;
    if (whet->doing_s >= whetstone_lasts_s(whet->doing)) {
        static const WhetDoing THEN[] = {
            [WHET_KNEELS] = WHET_RESTS,  [WHET_SETS] = WHET_RESTS,   [WHET_DRAWS] = WHET_GRINDS,
            [WHET_TURNS] = WHET_GRINDS,  [WHET_SHEATHES] = WHET_RESTS, [WHET_PACKS] = WHET_RISES,
            [WHET_RISES] = WHET_NOT,
        };
        whet->side ^= whet->doing == WHET_TURNS;
        whet->has_stone = whet->doing == WHET_SETS || whet->has_stone;
        whet->has_blade = whet->has_blade && whet->doing != WHET_SHEATHES;
        whet->has_stone = whet->has_stone && whet->doing != WHET_PACKS;
        begin(whet, whet->doing != WHET_WETS ? THEN[whet->doing]
                    : whet->has_blade        ? WHET_GRINDS
                                             : WHET_RESTS);
    }
    take_keys(whet, in);
    if (whet->doing == WHET_GRINDS) {
        grind(whet, in, edge, dt_s);
    } else if (whet->doing == WHET_LOOKS) {
        look_along(whet, in, dt_s);
    }
    run_water(whet, dt_s);
}

static void begin(Whetstone *whet, WhetDoing doing) {
    whet->doing = doing;
    whet->wish = WHET_NOT;
    whet->doing_s = 0;
    whet->along_per_s = whet->flow = 0;
    whet->has_blade |= doing == WHET_DRAWS;
}

/* what she does next, once she has finished what she is at */
static void take_keys(Whetstone *whet, const Input *in) {
    if (whet->doing == WHET_LOOKS && (!in->held[ACT_JUMP] || whet->wants_up)) {
        begin(whet, WHET_GRINDS);
    }
    if (whet->doing == WHET_GRINDS) {
        whet->wish = in->pressed[ACT_INTERACT] ? WHET_WETS
                     : in->pressed[ACT_ATTACK] ? WHET_TURNS
                                               : whet->wish;
    }
    if (whet->doing == WHET_GRINDS && whet->along_per_s == 0) {
        if (whet->wants_up) {
            begin(whet, WHET_SHEATHES);
        } else if (whet->wish != WHET_NOT) {
            begin(whet, whet->wish);
        } else if (in->held[ACT_JUMP]) {
            whet->roll_rad = whet->pitch_rad = 0;
            begin(whet, WHET_LOOKS);
        }
    }
    whet->asked |= in->pressed[ACT_INTERACT] && whet->doing != WHET_GRINDS;
    if (whet->doing != WHET_RESTS) {
        return;
    }
    if (whet->wants_up) {
        begin(whet, whet->has_stone ? WHET_PACKS : WHET_RISES);
    } else if (whet->asked) {
        whet->asked = false;
        begin(whet, whet->has_stone ? WHET_WETS : WHET_SETS);
    } else if (whet->has_stone && vec2_len(in->move) > 0) {
        begin(whet, WHET_DRAWS);
    }
}

/* Her hand follows the key: it sets off and comes to rest within the length of her arm. */
static void grind(Whetstone *whet, const Input *in, BladeEdge *edge, float dt_s) {
    const Vec2 push = vec2_rot(in->move, -whet->heading_rad);
    const float fast = STROKE_PER_S * (in->held[ACT_RUN] ? HURRIES : 1);
    const bool stops = whet->wants_up || whet->wish != WHET_NOT || in->held[ACT_JUMP];
    const float wanted = stops || fabsf(push.x) < 0.3f ? 0 : push.x * fast;
    const float was = whet->along_per_s, left = 1 - whet->along * (was > 0 ? 1.0f : -1.0f);
    const float most = HAND_PER_S2 * dt_s;
    float now = was + clampf(wanted - was, -most, most);
    if (now * was > 0) {
        const float ends = sqrtf(2 * HAND_PER_S2 * fmaxf(left, 0));
        now = clampf(now, -ends, ends);
    }
    whet->tilt_rad = clampf(whet->tilt_rad + push.y * TILT_RADPS * dt_s +
                                (now != 0 ? whet->drift * dt_s : 0),
                            TILT_LEAST_RAD, TILT_MOST_RAD);
    const float to = clampf(whet->along + now * dt_s, -1, 1);
    now = to == whet->along ? 0 : now;
    whet->along = to;
    whet->along_per_s = now;
    if ((was != 0 && now == 0) || was * now < 0) {
        count_stroke(whet);
    }
    rub(whet, edge, dt_s);
}

static void count_stroke(Whetstone *whet) {
    const bool is_whole = fabsf(whet->along - whet->stroke_from) > 1.6f;
    whet->strokes += is_whole;
    whet->stroke_from = whet->along;
    whet->flow = 0;
    whet->is_torn = false;
    whet->drift = DRIFT_RADPS * (2 * any(whet, whet->strokes) - 1);
}

/* Steel on stone: what the way of this step takes off, and how it sounds. */
static void rub(Whetstone *whet, BladeEdge *edge, float dt_s) {
    const float fast = fabsf(whet->along_per_s), rubs_m = RUBS_M_PER_WAY * fast * dt_s;
    if (fast == 0) {
        return;
    }
    const float off = whet->tilt_rad - WHET_GOOD_RAD;
    const float steep = smoothf(TILT_SCRAPES_RAD, 2 * TILT_SCRAPES_RAD, off);
    const float hurried = smoothf(1.35f * STROKE_PER_S, 1.9f * STROKE_PER_S, fast);
    const float dry = 1 - smoothf(0.04f, 0.22f, whet->wet);
    whet->scratches = fmaxf(steep, fmaxf(hurried, dry));
    whet->is_torn |= whet->scratches > 0.5f;
    const bool flows = fast > FLOWS_FROM_PER_S && !whet->is_torn;
    whet->flow = clampf(whet->flow + (flows ? dt_s : -2 * dt_s) / FLOWS_IN_S, 0, 1);
    const float lies = 1 - smoothf(TILT_GOOD_RAD, TILT_LOST_RAD, fabsf(off));
    const float grinds = lies * whet->flow * (1 - whet->scratches);
    float *worn = &edge->worn[whet->side];
    *worn = clampf(*worn + rubs_m * (SCRATCHES_PER_M * whet->scratches -
                                     GRINDS_PER_M * 2 * *worn * grinds),
                   0, 1);
    whet->slurry = fminf(whet->slurry + rubs_m * SLURRY_PER_M * grinds, 1);
    whet->wet = fmaxf(whet->wet - rubs_m * STROKE_DRIES, 0);
    whet->rubs_mps = RUBS_M_PER_WAY * fast;
}

static void look_along(Whetstone *whet, const Input *in, float dt_s) {
    const Vec2 turn = vec2_scale(vec2_rot(in->move, -whet->heading_rad), LOOK_RADPS * dt_s);
    whet->roll_rad = clampf(whet->roll_rad + turn.x, -LOOK_MOST_RAD, LOOK_MOST_RAD);
    whet->pitch_rad = clampf(whet->pitch_rad + turn.y, -LOOK_MOST_RAD, LOOK_MOST_RAD);
}

/* Water comes over the stone, darkens it, takes the slurry along over its edge and dries. */
static void run_water(Whetstone *whet, float dt_s) {
    whet->pours = whet->doing == WHET_WETS && whet->doing_s > POURS_FROM_S &&
                  whet->doing_s < POURS_TO_S;
    whet->wet = clampf(whet->wet + (whet->pours ? dt_s / 0.5f : -dt_s / DRIES_IN_S), 0, 1);
    if (whet->pours) {
        whet->slurry *= expf(-1.2f * dt_s);
        const Vec3 off = { 0.05f * (any(whet, whet->dropped) - 0.5f),
                           0.04f * (any(whet, whet->dropped + 7) - 0.5f), 0 };
        let_drop(whet, whetstone_place(whet, vec3_add(POURS_FROM_M, off)), (Vec3){ 0, 0, -0.3f });
    }
    /* it runs off where the blade pushes it, over the far end of the stone and of the plank */
    const bool pushes = whet->along_per_s != 0;
    whet->drips_in_s -= dt_s * whet->wet * (whet->has_stone ? 1 : 0) * (pushes ? 2.5f : 1);
    if (whet->drips_in_s <= 0 && whet->wet > 0.12f) {
        const float end = whet->along_per_s < 0 ? -1.0f : 1.0f;
        const Vec3 half = WHET_STONE_HALF_M, tub = WHET_TUB_AT_M;
        const Vec3 lip = { tub.x + end * (half.x + 0.004f),
                           tub.y + half.y * (1.8f * any(whet, whet->dropped + 3) - 0.9f),
                           WHET_STONE_TOP_M - 0.004f };
        const Vec3 out = vec3_sub(whetstone_place(whet, (Vec3){ end * 0.42f, 0, 0 }), whet->at);
        let_drop(whet, whetstone_place(whet, lip), out);
        whet->drips_in_s = 0.08f + 0.28f * any(whet, whet->dropped + 5);
    }
    for (int32_t i = 0; i < WHET_DROPS; i++) {
        WhetDrop *drop = &whet->drop[i];
        if (drop->age_s < 0) {
            continue;
        }
        drop->age_s = drop->age_s < DROP_LASTS_S ? drop->age_s + dt_s : -1;
        drop->mps.z -= GRAVITY_MPS2 * dt_s;
        drop->at = vec3_add(drop->at, vec3_scale(drop->mps, dt_s));
        const Vec3 tub = whetstone_place(whet, WHET_TUB_AT_M);
        const Vec2 off = { drop->at.x - tub.x, drop->at.y - tub.y };
        const Vec2 on = vec2_rot(off, -whet->heading_rad);
        const bool on_stone = fabsf(on.x) < WHET_STONE_HALF_M.x &&
                              fabsf(on.y) < WHET_STONE_HALF_M.y;
        const bool in_tub = vec2_len(on) < WHET_TUB_M.x;
        const float under_m = on_stone ? WHET_STONE_TOP_M : in_tub ? 0.8f * WHET_TUB_M.y : 0;
        if (drop->at.z < whet->at.z + under_m) {
            drop->age_s = -1;
            whet->landed.on_water += on_stone || in_tub;
            whet->landed.on_ground += !on_stone && !in_tub;
            whet->landed.at = drop->at;
        }
    }
}

static void let_drop(Whetstone *whet, Vec3 at, Vec3 mps) {
    whet->drop[whet->dropped % WHET_DROPS] = (WhetDrop){ at, mps, 0, whet->slurry };
    whet->dropped++;
}

static float any(const Whetstone *whet, int32_t nth) {
    return hash_unit(nth, (int32_t)whet->doing, whet->seed);
}

uint32_t whetstone_hash(const Whetstone *w) {
    const int32_t whole[] = { (int32_t)w->doing, w->side,      w->strokes, w->dropped,
                              w->has_stone,      w->has_blade, w->wants_up };
    const float state[] = { w->doing_s,  w->at.x,        w->at.y,     w->at.z,    w->heading_rad,
                            w->wet,      w->slurry,      w->along,    w->along_per_s,
                            w->tilt_rad, w->drift,       w->flow,     w->roll_rad, w->pitch_rad,
                            w->stroke_from, w->drips_in_s };
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, whole, sizeof whole);
    hash = fnv1a_bytes(hash, state, sizeof state);
    for (int32_t i = 0; i < WHET_DROPS; i++) {
        hash = fnv1a_bytes(hash, &w->drop[i].at, sizeof w->drop[i].at);
    }
    return hash;
}
