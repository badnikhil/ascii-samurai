/* fight_tale: the story of her fight. The beats are fixed and she wins; how the men's bodies and
 * blades get through them is up to fight_step. Each beat waits until the men are where it needs
 * them: they walk there on their own feet. */
#ifndef FIGHT_TALE_H
#define FIGHT_TALE_H
#include "bandits.h"
#include "fighter.h"

#define ALL_PRESS_S \
    0.6f /* they lean on her blade; then the great ring: whoever hears it waits for that */

typedef enum {
    BEAT_THEY_COME,
    BEAT_HE_RUSHES, /* the heavy one alone, all his weight behind it */
    BEAT_STOPPED,   /* by one hand; nothing moves but he */
    BEAT_THROWN,    /* by his own force */
    BEAT_STILL,
    BEAT_BOTH_COME,   /* from two sides at once */
    BEAT_GONE,        /* she is no longer there: their blades meet each other */
    BEAT_BEHIND_THEM, /* they stare at each other, then find her */
    BEAT_GATHER,      /* all three before her */
    BEAT_ALL_COME,
    BEAT_ALL_ON_HER, /* three blades on her one */
    BEAT_THEY_LIE,   /* a ring of force has thrown them */
    BEAT_THEY_RISE,  /* once more, and fetch their swords */
    BEAT_LAST_RUSH,  /* all three together */
    BEAT_LEAP,       /* time slows, and she is past them in one cut */
    BEAT_LANDED,     /* her back to them; nothing moves */
    BEAT_WIPES,
    BEAT_SHEATHES,
    BEAT_ALL_FALL, /* at the click of her guard */
    BEAT_COUNT
} TaleBeat;

typedef enum {
    SIGN_NONE,
    SIGN_CRACK, /* the ground under her takes what she takes */
    SIGN_RING,  /* a pressure outward from her */
    SIGN_WAVE,  /* the same, and it carries far: over the river */
    SIGN_STREAK, /* where she went faster than eyes */
    SIGN_GUST /* the same without a blade: only the air is torn, all along her way */
} TaleSignKind;

typedef struct { /* what the world should answer to, in the step it happens */
    TaleSignKind kind;
    Vec3 at, to;
    float hard; /* 0 .. 1 */
} TaleSign;

typedef struct {
    TaleBeat beat;
    float beat_s;                 /* of her time */
    int32_t of[BANDIT_KINDS + 1]; /* indices in the fight: the men by BanditKind, then she */
    Vec2 place, way;              /* where she stands; the way they came from, unit */
    Vec2 dash_from, dash_to, dash_by;
    float dash_s, dash_from_rad, dash_to_rad; /* dash_s below 0: she stands */
    float slow;                               /* how much slower time goes for the others: 0 .. 1 */
    float stare_s;
    bool struck[BANDIT_KINDS]; /* he has begun his part of the great blow */
    bool guards;
    bool alone;           /* the great blow, without the heavy one */
    bool falls_now;       /* the blow of all three */
    bool met;             /* the two blades, where she was */
    float eyes;           /* light in them, 0 .. 1 */
    MovePose holds, held; /* where her sword is on its way to, and from */
    float hold_s, hold_long_s;
    TaleSign sign; /* of this step */
} FightTale;

/* adds her and the three men to the fight */
void fight_tale_begin(FightTale *tale, Fight *fight, const Terrain *terrain, Vec2 place, Vec2 way);
/* the wishes of all for this step; then fight_step */
void fight_tale_step(FightTale *tale, Fight *fight, const Terrain *terrain, FighterWish wish[],
                     float dt_s);
#endif
