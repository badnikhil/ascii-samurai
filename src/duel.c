#include "duel.h"

#define VIEW_UP_M 0.25f
#define BEHIND_HER_RAD (-0.36f) /* so far beside the way she faces it looks */
#define LANDS_S 0.45f           /* of the beat in which the two run in: the first man is down */

#define THROWN_LEFT_RAD 0.45f /* the tall one flies farthest that way */

typedef struct { /* metres along the way, and from there to the camera */
    float ahead_m, far_m, per_s, pitch_rad;
} Framing;
static const Framing COMING = { 1.8f, 19, 3, 0.24f }, STOPS = { 1.1f, 14.5f, 3, 0.24f },
                     FLIES = { 2.8f, 19.5f, 7, 0.26f }, TWO = { -0.5f, 13.5f, 5, 0.26f },
                     ALL = { 0.6f, 12.0f, 3.2f, 0.42f }, OFF = { 3.4f, 21.0f, 6, 0.40f };

/* THROWER's sheath in his sash, (forward, left, up) from the pelvis, for legs as long as hers */
static const Vec3 SHEATH_AT = { 0.13f, 0.175f, 0.135f }, SHEATH_WAY = { -0.84f, 0.22f, -0.42f };

static void show_man(const Fighter *f, Bandit *man) {
    man->body = f->body;
    man->sword_prev[SIDE_RIGHT] = f->sword.prev;
    man->sword[SIDE_RIGHT] = f->sword.pose;
    man->has_sword[SIDE_RIGHT] = true;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        man->grip[side] = f->grip[side];
    }
    const float s = f->make.build.hip_m / HIP_HEIGHT_M;
    man->sheath_prev = man->sheath;
    man->sheath.mouth = vec3_add(f->body.joint[JOINT_PELVIS],
                                 body_axes_vector(&f->body.pelvis, vec3_scale(SHEATH_AT, s)));
    man->sheath.to_tip = vec3_norm(body_axes_vector(&f->body.pelvis, SHEATH_WAY));
}

static void show(const Duel *duel, Skeleton *her, HeroSword *sword, Bandits *bandits) {
    const Fighter *she = &duel->fight.all[duel->tale.of[BANDIT_KINDS]];
    *her = she->body;
    hero_sword_follow(sword, her, she->sword.pose.guard, &she->sword.pose.axes,
                      duel->tale.dash_s > 0);
    bandits->count = BANDIT_KINDS;
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        bandits->all[kind].kind = (BanditKind)kind;
        const Fighter *man = &duel->fight.all[duel->tale.of[kind]];
        show_man(man, &bandits->all[kind]);
        bandits_come_down(bandits, kind, man->lands, man->lands_mps);
    }
}

void duel_begin(Duel *duel, const Terrain *terrain, uint32_t seed, Vec2 place, Vec2 way) {
    fight_begin(&duel->fight, seed);
    fight_tale_begin(&duel->tale, &duel->fight, terrain, place, way);
    duel->place = place;
    duel->way = vec2_norm(way);
    duel->runs = true;
}

void duel_step(Duel *duel, const Terrain *terrain, Skeleton *her, HeroSword *sword,
               Bandits *bandits, float dt_s) {
    FighterWish wish[BANDIT_KINDS + 1];
    fight_tale_step(&duel->tale, &duel->fight, terrain, wish, dt_s);
    fight_step(&duel->fight, wish, terrain, dt_s);
    show(duel, her, sword, bandits);
}

Vec3 duel_her_feet(const Duel *duel, const Terrain *terrain) {
    const Vec3 hips = duel->fight.all[duel->tale.of[BANDIT_KINDS]].body.joint[JOINT_PELVIS];
    return (Vec3){ hips.x, hips.y, terrain_height(terrain, hips.x, hips.y) };
}

static const Framing *framing_of(const FightTale *tale) {
    switch (tale->beat) {
    case BEAT_THEY_COME: return &COMING;
    case BEAT_HE_RUSHES:
    case BEAT_STOPPED: return &STOPS;
    case BEAT_THROWN:
    case BEAT_STILL: return &FLIES;
    case BEAT_BOTH_COME: return tale->beat_s < LANDS_S ? &FLIES : &TWO;
    case BEAT_GONE:
    case BEAT_BEHIND_THEM: return &TWO;
    case BEAT_THEY_LIE: return &OFF;
    default: return &ALL;
    }
}

DuelView duel_view(const Duel *duel, const Terrain *terrain) {
    const FightTale *tale = &duel->tale;
    const Framing *framing = framing_of(tale);
    const bool is_late = tale->beat >= BEAT_GATHER;
    const Vec2 way = is_late ? tale->way : duel->way;
    const Vec2 at = vec2_add(
        is_late ? tale->place : duel->place,
        vec2_scale(vec2_rot(way, framing == &OFF ? THROWN_LEFT_RAD : 0), framing->ahead_m));
    return (DuelView){ { at.x, at.y, terrain_height(terrain, at.x, at.y) + VIEW_UP_M },
                       atan2f(way.y, way.x) + (is_late ? BEHIND_HER_RAD : PI_F / 2),
                       framing->pitch_rad,
                       framing->far_m,
                       framing->per_s };
}

uint32_t duel_hash(const Duel *duel) {
    return duel->runs ? fight_hash(&duel->fight) : 0;
}
