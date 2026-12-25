#include "duel.h"

#include "rotation.h"

#define LANDS_S 0.45f /* of the beat in which the two run in: the first man is down */
#define SHOCK_S 0.25f /* of their stare: both blades have come to rest */
#define CLOTH_SLOWS 0.6f
#define CHIN_UP_RAD 0.42f /* so far that her eyes are seen under the hat */
#define CHIN_PER_S 4.5f
#define SHINES_MPS 40.0f

typedef enum {
    FROM_BANK,  /* the river behind them, the men come from the right */
    FROM_FRONT, /* into her face, those she has left behind her */
    FROM_BEHIND /* over her shoulder: they stand left, before and right of her */
} ViewSide;

typedef struct {
    ViewSide from;
    float ahead_m, up_m; /* the middle of the picture, from her place */
    float far_m, pitch_rad;
    float per_s;
    float beside_rad; /* it looks so far beside the way that goes with `from` */
} Framing;
static const Framing COMING = { FROM_BANK, 1.8f, 0.25f, 19, 0.24f, 3, 0 },
                     STOPS = { FROM_BANK, 1.1f, 0.25f, 14.5f, 0.24f, 3, 0 },
                     FLIES = { FROM_BANK, 2.8f, 0.25f, 19.5f, 0.26f, 7, 0 },
                     TWO = { FROM_BANK, -0.5f, 0.25f, 13.5f, 0.26f, 5, 0 },
                     CREEPS = { FROM_BANK, -0.4f, 0.35f, 11.0f, 0.24f, 2, 0 },
                     FACE = { FROM_FRONT, 0, 0.95f, 5.0f, 0.03f, 6, 0.02f },
                     ALL = { FROM_BEHIND, 0.6f, 0.25f, 8.5f, 0.28f, 4, 1.10f },
                     OFF = { FROM_BEHIND, 3.2f, 0.20f, 16.5f, 0.38f, 5, 0.10f },
                     THEY_RISE = { FROM_BEHIND, 4.5f, 0.30f, 14.0f, 0.24f, 2, -0.55f },
                     PASSES = { FROM_BANK, 4.3f, 0.15f, 13.0f, 0.13f, 6, PI_F },
                     BACK = { FROM_FRONT, -1.1f, 0.30f, 6.4f, 0.06f, 4, 0.42f },
                     GUARD = { FROM_FRONT, -0.5f, 0.15f, 3.6f, 0.04f, 2.0f, 0.42f },
                     THEY_FALL = { FROM_FRONT, -1.6f, 0.15f, 6.2f, 0.10f, 2.5f, 0.42f };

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

static BodyAxes with_chin_up(const BodyAxes *head, float by_rad) {
    const Vec3 turn = vec3_scale(head->left, -by_rad);
    return body_axes_from(head->left, rotation_apply(turn, head->up));
}

static bool sees_her_face(const FightTale *tale) {
    return (tale->beat == BEAT_GONE && tale->stare_s > SHOCK_S) || tale->beat == BEAT_BEHIND_THEM;
}

static void show(const Duel *duel, Skeleton *her, HeroSword *sword, Bandits *bandits) {
    const Fighter *she = &duel->fight.all[duel->tale.of[BANDIT_KINDS]];
    *her = she->body;
    her->head_prev = with_chin_up(&she->body.head_prev, duel->chin_was_rad);
    her->head = with_chin_up(&she->body.head, duel->chin_rad);
    sword->channel[SWORD_SHEATH_TURN] = she->wish.sheath_turn;
    sword->channel[SWORD_LEFT_MOUTH] = duel->tale.beat >= BEAT_SHEATHES ? she->wish.left_goes : 0;
    hero_sword_follow(sword, her, she->sword.pose.guard, &she->sword.pose.axes,
                      duel->tale.dash_s > 0);
    if (duel->tale.beat == BEAT_LEAP && duel->tale.dash_s > 0) { /* as bright as a cut can be */
        sword->trail_mps[sword->trail_head] = SHINES_MPS;
    }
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
    duel->lost_s += (double)(duel->tale.slow * dt_s);
    duel->chin_was_rad = duel->chin_rad;
    duel->chin_rad += ((sees_her_face(&duel->tale) ? CHIN_UP_RAD : 0) - duel->chin_rad) *
                      fminf(CHIN_PER_S * dt_s, 1);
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
    case BEAT_GONE: return sees_her_face(tale) ? &FACE : &CREEPS;
    case BEAT_BEHIND_THEM: return &FACE;
    case BEAT_THEY_LIE: return &OFF;
    case BEAT_THEY_RISE:
    case BEAT_LAST_RUSH: return &THEY_RISE;
    case BEAT_LEAP: return &PASSES;
    case BEAT_LANDED:
    case BEAT_WIPES: return &BACK;
    case BEAT_SHEATHES: return &GUARD;
    case BEAT_ALL_FALL: return &THEY_FALL;
    default: return &ALL;
    }
}

DuelView duel_view(const Duel *duel, const Terrain *terrain) {
    const FightTale *tale = &duel->tale;
    const Framing *framing = framing_of(tale);
    Vec2 place = duel->place, way = duel->way;
    float yaw_rad = atan2f(way.y, way.x) + PI_F / 2;
    if (framing->from == FROM_FRONT) {
        place = tale->dash_to;
        yaw_rad = tale->dash_to_rad + PI_F;
    } else if (framing->from == FROM_BEHIND) {
        place = tale->place;
        way = tale->way;
        yaw_rad = atan2f(way.y, way.x);
    }
    const Vec2 at = vec2_add(place, vec2_scale(way, framing->ahead_m));
    return (DuelView){ { at.x, at.y, terrain_height(terrain, at.x, at.y) + framing->up_m },
                       yaw_rad + framing->beside_rad,
                       framing->pitch_rad,
                       framing->far_m,
                       framing->per_s };
}

float duel_cloth_s(const Duel *duel, float dt_s) {
    return dt_s * (1 - CLOTH_SLOWS * duel->tale.slow);
}

uint32_t duel_hash(const Duel *duel) {
    return duel->runs ? fight_hash(&duel->fight) : 0;
}
