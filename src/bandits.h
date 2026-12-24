/* bandits: the three men who come for her. Who moves them hands over their joints and swords, step
 * by step; here is only what they are: how tall and broad, and how long their blades. */
#ifndef BANDITS_H
#define BANDITS_H
#include <stdbool.h>
#include <stdint.h>

#include "fall.h"
#include "hero_sword.h"
#include "skeleton.h"
#include "terrain.h"
#include "thrown_katana.h"

typedef enum {
    BANDIT_THROWER, /* tall and lean, long loose hair, a torn coat, the empty sheath */
    BANDIT_HEAVY,   /* broad, bare forearms, a nodachi */
    BANDIT_QUICK,   /* small, a dark hood and an iron half mask, two short swords */
    BANDIT_KINDS
} BanditKind;

typedef struct { /* at a step, with what it was a step ago. Points in the world, metres */
    BanditKind kind;
    Skeleton body; /* its limbs as long as bandit_build says */
    /* by the hand that holds it; one held in both hands is that of SIDE_RIGHT */
    KatanaPose sword[SIDE_COUNT], sword_prev[SIDE_COUNT];
    bool has_sword[SIDE_COUNT];
    float grip[SIDE_COUNT];     /* 0 open .. 1 closed round the hilt */
    Sheath sheath, sheath_prev; /* THROWER's; the others wear theirs where they wear them */
    float on_mouth;             /* 0 .. 1: his left hand holds the mouth of the sheath */
} Bandit;

typedef struct {
    Bandit all[BANDIT_KINDS];
    int32_t count;
    bool falls[BANDIT_KINDS]; /* bandits_step moves these; the others whoever directs them */
    Fall fall[BANDIT_KINDS];
} Bandits;

/* His strength goes: from his present pose down to where he lies. push_mps: how fast his trunk
 * goes; the seed: which leg gives first. His hands open; he lets go of his swords. */
void bandits_fall(Bandits *bandits, int32_t which, Vec3 push_mps, uint32_t seed);
void bandits_step(Bandits *bandits, const Terrain *terrain, float dt_s);

/* the lengths to bend his limbs by */
BodyBuild bandit_build(BanditKind kind);
float bandit_blade_m(BanditKind kind); /* guard to tip */
float bandit_hilt_m(BanditKind kind);
/* The middle of a blade over the straight line from guard to tip. A blade of BLADE_M is curved as
 * hers and the thrown one are. */
float bandit_curve_m(BanditKind kind, float along_m);
/* where a sword is that lies in THROWER's sheath: guard on the mouth, edge up */
KatanaPose bandit_sheathed(const Bandit *bandit);
#endif
