#include "duel.h"

#include "rotation.h"

#define LANDS_S 0.45f /* of the beat in which the two run in: the first man is down */
#define SHOCK_S \
    0.15f /* of their stare: then the camera goes, to stand still before her eyes for a second */
#define CLOTH_SLOWS 0.6f
#define CATCH_HARD 0.8f   /* the ring of the thrown sword */
#define CHIN_UP_RAD 0.42f /* so far that her eyes are seen under the hat */
#define CHIN_PER_S 4.5f
#define DROPS_HARDER 1.6f
#define SHINES_MPS 40.0f
#define SHEATH_RISES 0.12f

typedef enum {
    FROM_BANK,  /* the river behind them, the men come from the right */
    FROM_THEM,  /* from behind the heavy one, who waits, towards her */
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
static const Framing SITS = { FROM_BANK, 0.25f, -0.22f, 5.6f, 0.17f, 30, 0.37f },
                     GETS_UP = { FROM_BANK, 1.5f, -0.05f, 9.5f, 0.23f, 2.2f, 0.25f },
                     WAITS = { FROM_THEM, 0.3f, 0.10f, 10.8f, 0.24f, 1.35f, -0.13f },
                     STOPS = { FROM_BANK, 1.1f, 0.25f, 14.5f, 0.24f, 3, 0 },
                     FLIES = { FROM_BANK, 2.8f, 0.25f, 19.5f, 0.26f, 7, 0 },
                     TWO = { FROM_BANK, -0.5f, 0.25f, 13.5f, 0.26f, 5, 0 },
                     CREEPS = { FROM_BANK, -0.4f, 0.35f, 11.0f, 0.24f, 2, 0 },
                     FACE = { FROM_FRONT, 0, 0.95f, 5.0f, 0.03f, 8, 0.02f },
                     ALL = { FROM_BEHIND, 0.6f, 0.25f, 8.5f, 0.28f, 4, 1.10f },
                     OFF = { FROM_BEHIND, 3.2f, 0.20f, 16.5f, 0.38f, 5, 0.10f },
                     THEY_RISE = { FROM_BEHIND, 3.8f, 0.30f, 13.5f, 0.24f, 1.3f, -0.85f },
                     RUSH = { FROM_BEHIND, 3.5f, 0.15f, 14.8f, 0.13f, 5, -2.25f },
                     PASSES = { FROM_BEHIND, 4.9f, 0.15f, 12.3f, 0.13f, 4, -2.25f },
                     BACK = { FROM_FRONT, -1.6f, 0.30f, 6.4f, 0.06f, 4, 0.50f },
                     GUARD = { FROM_FRONT, -0.9f, 0.20f, 4.1f, 0.04f, 2.0f, 0.50f },
                     THEY_FALL = { FROM_FRONT, -1.9f, 0.15f, 6.5f, 0.10f, 2.5f, 0.50f };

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
    Vec3 way = body_axes_vector(&f->body.pelvis, SHEATH_WAY);
    way.z = fminf(way.z, SHEATH_RISES); /* the sash gives: it does not stand up from who lies */
    man->sheath.to_tip = vec3_norm(way);
}

static const Fighter *her_of(const Duel *duel) {
    return &duel->fight.all[duel->tale.of[BANDIT_KINDS]];
}

static BodyAxes with_chin_up(const BodyAxes *head, float by_rad) {
    const Vec3 turn = vec3_scale(head->left, -by_rad);
    return body_axes_from(head->left, rotation_apply(turn, head->up));
}

static bool sees_her_face(const FightTale *tale) {
    return (tale->beat == BEAT_GONE && tale->stare_s > SHOCK_S) || tale->beat == BEAT_BEHIND_THEM;
}

/* where the fight has it, not on its way as when she walks */
static void hold(HeroSword *sword, SwordChannel which, float to) {
    sword->channel[which] = to;
    sword->rate[which] = 0;
}

static void show_her(const Duel *duel, Skeleton *her, HeroSword *sword) {
    const Fighter *she = her_of(duel);
    *her = she->body;
    her->head_prev = with_chin_up(&she->body.head_prev, duel->chin_was_rad);
    her->head = with_chin_up(&she->body.head, duel->chin_rad);
    hold(sword, SWORD_SHEATH_TURN, she->wish.sheath_turn);
    hold(sword, SWORD_LEFT_MOUTH, she->wish.left_goes);
    hold(sword, SWORD_RIGHT, she->grip[SIDE_RIGHT]); /* or her fingers stay open beside the hilt */
    hero_sword_follow(sword, her, she->sword.pose.guard, &she->sword.pose.axes,
                      duel->tale.dash_s > 0);
    if (duel->tale.beat == BEAT_LEAP && duel->tale.dash_s > 0) { /* as bright as a cut can be */
        sword->trail_mps[sword->trail_head] = SHINES_MPS;
    }
}

static void show_men(const Duel *duel, Bandits *bandits) {
    /* those who drop at the end throw up more dust than their weight would */
    const float lands = duel->tale.beat == BEAT_ALL_FALL ? DROPS_HARDER : 1;
    bandits->count = BANDIT_KINDS;
    for (int32_t kind = 0; kind < BANDIT_KINDS; kind++) {
        bandits->all[kind].kind = (BanditKind)kind;
        const Fighter *man = &duel->fight.all[duel->tale.of[kind]];
        show_man(man, &bandits->all[kind]);
        bandits_come_down(bandits, kind, man->lands, man->lands_mps * lands);
    }
}

void duel_begin(Duel *duel, const Terrain *terrain, uint32_t seed, Vec2 place, Vec2 way) {
    fight_begin(&duel->fight, seed);
    fight_tale_begin(&duel->tale, &duel->fight, terrain, place, way);
    duel->place = place;
    duel->way = vec2_norm(way);
    duel->runs = true;
}

/* the ring that goes out from the thrown sword as she stops it */
static void ring_of_the_catch(Duel *duel, const HerParts *her) {
    if (duel_opening_catches(&duel->opening, her->sit)) {
        const Vec3 at = katana_tip(&her->thrown->pose);
        duel->tale.sign = (TaleSign){ SIGN_WAVE, at, at, CATCH_HARD };
    }
}

void duel_step(Duel *duel, const Terrain *terrain, const HerParts *her, Bandits *bandits,
               float dt_s) {
    const bool opens = duel->opening.runs;
    if (opens) {
        duel_opening_step(&duel->opening, her, her_of(duel), terrain, dt_s);
    }
    if (!duel_opening_they_come(&duel->opening)) {
        bandits->count = 0;
        return;
    }
    FighterWish wish[BANDIT_KINDS + 1];
    fight_tale_step(&duel->tale, &duel->fight, terrain, wish, dt_s);
    fight_step(&duel->fight, wish, terrain, dt_s);
    ring_of_the_catch(duel, her);
    duel->lost_s += (double)(duel->tale.slow * dt_s);
    duel->chin_was_rad = duel->chin_rad;
    duel->chin_rad += ((sees_her_face(&duel->tale) ? CHIN_UP_RAD : 0) - duel->chin_rad) *
                      fminf(CHIN_PER_S * dt_s, 1);
    show_men(duel, bandits);
    if (!opens) {
        show_her(duel, her->body, her->sword);
        her->outfit->tail_low = duel->tale.beat >= BEAT_LEAP; /* she comes down hard */
    }
}

Vec3 duel_her_feet(const Duel *duel, const Terrain *terrain) {
    const Vec3 hips = duel->fight.all[duel->tale.of[BANDIT_KINDS]].body.joint[JOINT_PELVIS];
    return (Vec3){ hips.x, hips.y, terrain_height(terrain, hips.x, hips.y) };
}

static const Framing *framing_of(const FightTale *tale) {
    switch (tale->beat) {
    case BEAT_THEY_COME: return &WAITS;
    case BEAT_HE_RUSHES:
    case BEAT_STOPPED: return &STOPS;
    case BEAT_THROWN:
    case BEAT_STILL: return &FLIES;
    case BEAT_BOTH_COME: return tale->beat_s < LANDS_S ? &FLIES : &TWO;
    case BEAT_GONE: return sees_her_face(tale) ? &FACE : &CREEPS;
    case BEAT_BEHIND_THEM: return &FACE;
    case BEAT_THEY_LIE: return &OFF;
    case BEAT_THEY_RISE: return &THEY_RISE;
    case BEAT_LAST_RUSH: return &RUSH;
    case BEAT_LEAP: return &PASSES; /* from ahead: she flies towards the eye */
    case BEAT_LANDED:
    case BEAT_WIPES: return &BACK;
    case BEAT_SHEATHES: return &GUARD;
    case BEAT_ALL_FALL: return &THEY_FALL;
    default: return &ALL;
    }
}

DuelView duel_view(const Duel *duel, const Terrain *terrain) {
    const FightTale *tale = &duel->tale;
    const Framing *framing = duel_opening_is_near(&duel->opening) ? &SITS
                             : duel->opening.runs                 ? &GETS_UP
                                                                  : framing_of(tale);
    Vec2 place = duel->place, way = duel->way;
    float yaw_rad = atan2f(way.y, way.x) + PI_F / 2;
    if (framing->from == FROM_THEM) {
        yaw_rad = atan2f(way.y, way.x) + PI_F;
    } else if (framing->from == FROM_FRONT) {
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
