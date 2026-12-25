#include "duel.h"

/* the middle of the picture, from her place along the way they come; how far the camera is */
#define FIRST_AHEAD_M 1.8f
#define FIRST_FAR_M 19.5f
#define LATER_AHEAD_M 0.3f
#define LATER_FAR_M 17.5f
#define VIEW_PITCH_RAD 0.24f
#define VIEW_UP_M 0.6f /* they stand a little below the middle: the river is behind them */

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
    hero_sword_follow(sword, her, she->sword.pose.guard, &she->sword.pose.axes);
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

DuelView duel_view(const Duel *duel, const Terrain *terrain) {
    const bool is_late = duel->tale.beat >= BEAT_GATHER;
    const Vec2 at =
        vec2_add(duel->place, vec2_scale(duel->way, is_late ? LATER_AHEAD_M : FIRST_AHEAD_M));
    return (DuelView){ { at.x, at.y, terrain_height(terrain, at.x, at.y) + VIEW_UP_M },
                       atan2f(duel->way.y, duel->way.x) + PI_F / 2,
                       VIEW_PITCH_RAD,
                       is_late ? LATER_FAR_M : FIRST_FAR_M };
}

uint32_t duel_hash(const Duel *duel) {
    return duel->runs ? fight_hash(&duel->fight) : 0;
}
