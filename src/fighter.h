/* fighter: somebody with a sword in a real fight, she as well as the men. Nothing here is a film:
 * a mind says what it wants (FighterWish), the body does what a body can.
 *
 * From the ground up: feet stand still or step; the hips are carried by the feet; the trunk turns
 * after the hips; hands of limited strength pull at the hilt; the sword has a mass and goes where
 * that and whatever it meets lets it go. A blade never passes through a blade, a hat or a body
 * (fight_step; inside it goes in FIGHT_PARTS smaller steps). All of it goes with the seed and the
 * steps alone: the same seed, the same fight. */
#ifndef FIGHTER_H
#define FIGHTER_H
#include <stdbool.h>
#include <stdint.h>

#include "stance.h"
#include "terrain.h"

#define FIGHTERS_MAX 4
#define FIGHT_EVENTS_MAX 32
#define FIGHT_PARTS 16

typedef enum {
    MOVE_NONE,       /* on guard */
    MOVE_CUT_RIGHT,  /* from his right shoulder down to the left */
    MOVE_CUT_LEFT,   /* from the left shoulder down to the right */
    MOVE_CUT_DOWN,   /* straight from above */
    MOVE_CUT_ACROSS, /* level, from his right to the left */
    MOVE_CUT_RISING, /* from low at the right upwards to the left */
    MOVE_THRUST,
    MOVE_PARRY, /* the blade goes where the other's comes; at the right moment it throws it off */
    MOVE_COUNT
} FighterMove;

typedef enum {
    PHASE_GUARD,
    PHASE_WIND_UP, /* it can be read, and still be broken off */
    PHASE_CUT,
    PHASE_THROUGH, /* the sword runs out */
    PHASE_RECOVER, /* open until this is over */
    PHASE_REELS,   /* hit, or his blade was thrown off: does nothing but keep his feet */
    PHASE_FALLS    /* for good */
} FighterPhase;

typedef struct {      /* of a mind, for a step */
    FighterMove move; /* begins when the body is free for it (fighter_is_free) */
    bool breaks_off;  /* a wind-up goes back to the guard */
    int32_t at;       /* whom he faces and cuts at: an index in the fight; -1 nobody */
    Vec2 go_mps;      /* over the ground, in the world; he steps, he does not glide */
    float face_rad;   /* only if `at` is -1 */
    float hurry;      /* 0 calm .. 1 as fast as he can */
} FighterWish;

typedef struct { /* what makes one other than the next; fixed for the fight */
    BodyBuild build;
    float body_kg;
    float blade_m, hilt_m, sword_kg;
    float strength;                 /* of the hands and legs, 1: hers */
    float quick;                    /* of the moves, 1: hers */
    float firm;                     /* how much he takes before he falls, 1: hers */
    float hat_radius_m, hat_apex_m; /* 0: no hat */
} FighterMake;

typedef struct { /* a sword as it goes through space */
    KatanaPose pose, prev;
    Vec3 vel_mps; /* of its centre of mass */
    Vec3 spin_radps;
} FighterSword;

typedef struct {
    Vec3 from, to;          /* of the ankle over the ground */
    float from_rad, to_rad; /* the way the toes point */
    float step_s, left_s;   /* the step takes so long, and so much of it is left; 0: it stands */
} FighterFoot;

typedef struct {
    FighterMake make;
    FighterWish wish; /* the last one */
    /* for minds: read as much of the others as eyes would see */
    FighterMove move;
    FighterPhase phase;
    float phase_s, phase_long_s; /* since it began; it takes so long */
    float poise;                 /* 1 sound .. 0 he falls */
    bool fell;
    int32_t parried_steps; /* since his own parry threw a blade off; -1 never */
    /* the body */
    Vec3 hips, hips_mps;
    float face_rad, face_radps;   /* the hips */
    float chest_rad, chest_radps; /* against the hips */
    Vec2 lean, lean_ps;           /* of the trunk in the world */
    FighterFoot foot[SIDE_COUNT];
    FighterSword sword;
    Stance stance;
    Skeleton body; /* what comes of it all; prev as everywhere */
} Fighter;

typedef enum {
    MEETS_STEEL,  /* blade on blade */
    MEETS_BODY,   /* a blade in cloth and body */
    MEETS_WOOD,   /* a hat, a sheath */
    MEETS_FINGERS /* skin on steel: no ring */
} FightMeets;

typedef struct { /* for sound, sparks, dust, and minds */
    FightMeets with;
    int32_t who, whom; /* whose blade; whose blade or body it met */
    Vec3 at, normal;   /* from whom to who */
    float impulse_ns;  /* how hard */
    float slide_mps;   /* along each other */
    bool is_new;       /* else they were touching a step ago: it slides */
    float along[2];    /* on who's blade and on whom's, metres from the guard */
} FightEvent;

typedef struct {
    Fighter all[FIGHTERS_MAX];
    int32_t count;
    uint32_t seed, step;
    /* what met in the last step */
    FightEvent event[FIGHT_EVENTS_MAX];
    int32_t event_count;
    /* since the last step they were apart: by pairs, who's blade against whom's blade or body */
    bool touches[2][FIGHTERS_MAX][FIGHTERS_MAX];
    int32_t held_back; /* steps not taken whole because something would have gone into another */
} Fight;

void fight_begin(Fight *fight, uint32_t seed);
/* on his feet at `at`, on guard; returns his index */
int32_t fight_add(Fight *fight, const FighterMake *make, const Terrain *terrain, Vec2 at,
                  float face_rad);
/* one step for all, each by his wish */
void fight_step(Fight *fight, const FighterWish wish[], const Terrain *terrain, float dt_s);
bool fighter_is_free(const Fighter *fighter); /* a move that is wished for begins now */
/* from hips to hips where the outer third of his blade meets the other */
float fighter_reach_m(const Fighter *fighter);
uint32_t fight_hash(const Fight *fight);
#endif
