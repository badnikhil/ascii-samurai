/* bandits: the three men who come for her. Who moves them hands over their joints and swords, step
 * by step; here is only what they are: how tall and broad, and how long their blades. */
#ifndef BANDITS_H
#define BANDITS_H
#include <stdbool.h>
#include <stdint.h>

#include "fall.h"
#include "hero_sword.h"
#include "shock.h"
#include "skeleton.h"
#include "sword_drop.h"
#include "terrain.h"
#include "thrown_katana.h"

typedef enum {
    BANDIT_THROWER, /* tall and lean, long loose hair, a torn coat, the empty sheath */
    BANDIT_HEAVY,   /* broad, bare forearms, a nodachi */
    BANDIT_QUICK,   /* small, a dark hood and an iron half mask, two short swords */
    BANDIT_KINDS
} BanditKind;

/* What hangs loose lags behind him: so far its ends are from where they would hang on him at rest.
 * Hair and the skirts of the coat in SWING_WAYS directions round him, the first ahead, then to his
 * left; then the two cuffs. */
#define SWING_WAYS 8
typedef enum {
    SWING_HAIR,
    SWING_COAT = SWING_HAIR + SWING_WAYS,
    SWING_CUFF = SWING_COAT + SWING_WAYS,
    SWING_COUNT = SWING_CUFF + SIDE_COUNT
} Swing;

typedef struct { /* at a step, with what it was a step ago. Points in the world, metres */
    BanditKind kind;
    Skeleton body; /* its limbs as long as bandit_build says */
    /* by the hand that holds it; one held in both hands is that of SIDE_RIGHT */
    KatanaPose sword[SIDE_COUNT], sword_prev[SIDE_COUNT];
    bool has_sword[SIDE_COUNT];
    float grip[SIDE_COUNT];     /* 0 open .. 1 closed round the hilt */
    Sheath sheath, sheath_prev; /* THROWER's; the others wear theirs where they wear them */
    float on_mouth;             /* 0 .. 1: his left hand holds the mouth of the sheath */
    /* bandits_step writes these, metres in the world; all 0 is a man at rest */
    Vec3 swing[SWING_COUNT], swing_prev[SWING_COUNT];
} Bandit;

#define KNOCKS_MAX 16
typedef struct { /* what came down on the ground, for sound and dust */
    Vec3 at;
    float hard;    /* a man: 1 is the trunk of a heavy one; a blade: 1 is 4 m/s */
    int32_t steps; /* since then */
    BanditKind kind;
    bool is_blade;
} BanditKnock;

typedef struct {
    Bandit all[BANDIT_KINDS];
    int32_t count;
    bool falls[BANDIT_KINDS]; /* bandits_step moves these; the others whoever directs them */
    Fall fall[BANDIT_KINDS];
    SwordDrop drop[BANDIT_KINDS][SIDE_COUNT];
    bool drops[BANDIT_KINDS][SIDE_COUNT]; /* they are out of his hands */
    Shock shock;                          /* a gust in their cloth */
    BanditKnock knock[KNOCKS_MAX];        /* a new one replaces the oldest */
    int32_t knocks;                       /* so many in all */
    struct {                              /* of what hangs on each: its ends in the world */
        Vec3 at[SWING_COUNT], vel_mps[SWING_COUNT], off[SWING_COUNT];
        bool hangs; /* else it begins at rest */
    } loose[BANDIT_KINDS];
} Bandits;

/* His strength goes: from his present pose down to where he lies. push_mps: how fast his trunk
 * goes; the seed: which leg gives first. His hands open, and his swords fall beside him. All three
 * at once: QUICK is down first, HEAVY last. */
void bandits_fall(Bandits *bandits, int32_t which, Vec3 push_mps, uint32_t seed);
/* after whoever directs them has set their pose of this step */
/* something of him met the ground in this step: dust, and a thud. bandits_step does it for those
 * it moves itself */
void bandits_come_down(Bandits *bandits, int32_t which, Vec3 at, float mps);
void bandits_step(Bandits *bandits, const Terrain *terrain, Vec2 wind_mps, float dt_s);

/* the lengths to bend his limbs by */
BodyBuild bandit_build(BanditKind kind);
float bandit_blade_m(BanditKind kind); /* guard to tip */
float bandit_hilt_m(BanditKind kind);
/* The middle of a blade over the straight line from guard to tip. A blade of BLADE_M is curved as
 * hers and the thrown one are. */
float bandit_curve_m(BanditKind kind, float along_m);
/* where a sword is that lies in THROWER's sheath: guard on the mouth, edge up */
KatanaPose bandit_sheathed(const Bandit *bandit);
/* that sheath in his sash, for whoever sets his joints; before it, sheath is that of the step
 * before
 */
void bandits_wear_sheath(Bandit *man);
#endif
