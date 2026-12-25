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

#include "fall.h"
#include "fight_feet.h"
#include "fight_looks.h"
#include "fight_moves.h"
#include "fight_run.h"
#include "fight_steel.h"
#include "hero_sword.h"
#include "rise.h"
#include "stance.h"
#include "sword_flight.h"
#include "terrain.h"

#define FIGHTERS_MAX 4
#define FIGHT_EVENTS_MAX 32
#define FIGHT_PARTS 16

typedef struct {            /* of a mind, for a step */
    FighterMove move;       /* begins when the body is free for it (fighter_is_free) */
    bool breaks_off;        /* a wind-up goes back to the guard */
    int32_t at;             /* whom he faces and cuts at: an index in the fight; -1 nobody */
    Vec2 go_mps;            /* over the ground, in the world; he steps, he does not glide */
    float face_rad;         /* only if `at` is -1 */
    float hurry;            /* 0 calm .. 1 as fast as he can */
    FighterPosture posture; /* he waits in */
    bool aims;              /* goes and cuts at `aim`, not at whom he faces */
    Vec2 aim;
    float slow;  /* his time goes slower by this share */
    bool frozen; /* and now it stands still: nothing of him moves, whatever else is wished */
    bool holds;  /* wound up he waits with the cut; in the cut he stops where it should have met */
    /* fight_looks.h: he looks at that one while he faces whom he faces */
    bool looks;
    int32_t looks_at;
    float fear; /* 0 .. 1: half a step back, the point sinks, glances at the others */
    /* for her alone (FighterMake.legend) */
    bool poses; /* her sword is where `pose` says, whatever stands against it */
    MovePose pose;
    bool one_hand;
    bool dashes; /* she is at dash_to at the end of the step */
    Vec2 dash_to;
    /* The same through the air, up_m higher than she stands; her blade goes through all. 0: no ..
     * 1; between: in one step only so much of the way to that height, lean and turn. */
    float flies;
    float up_m;
    Vec3 feet[SIDE_COUNT]; /* then: under her ankles, in the world */
    float to_sheath;       /* 0 her sword is as `pose` says .. 1 in line with its sheath, */
    float out_m;           /* so much of it out */
    float sheath_turn;     /* the sheath: 0 as she wears it .. 1 drawn back and laid flat */
    float left_goes;       /* 0 her left hand hangs .. 1 it is at left_at, in the world */
    Vec3 left_at;
} FighterWish;

typedef struct { /* what makes one other than the next; fixed for the fight */
    BodyBuild build;
    float body_kg;
    float blade_m, hilt_m, sword_kg;
    float strength;                 /* of the hands and legs, 1: hers */
    float quick;                    /* of the moves, 1: hers */
    float firm;                     /* how much he takes before he falls, 1: hers */
    float hat_radius_m, hat_apex_m; /* 0: no hat */
    bool legend;                    /* nothing moves her */
} FighterMake;

typedef enum {
    SWORD_IN_HANDS,
    SWORD_FLIES,
    SWORD_LIES,  /* or sticks in the ground */
    SWORD_TAKEN, /* his hand goes to it and draws it out */
} SwordWhere;

typedef struct { /* a sword as it goes through space */
    KatanaPose pose, prev;
    Vec3 vel_mps; /* of its centre of mass */
    Vec3 spin_radps;
    SwordWhere where;
    float since_s; /* it is there */
    SwordFlight flight;
} FighterSword;

typedef struct {
    FighterMake make;
    FighterWish wish; /* the last one */
    /* for minds: read as much of the others as eyes would see */
    FighterMove move;
    FighterPhase phase;
    float phase_s, phase_long_s; /* since it began; it takes so long */
    float poise;                 /* 1 sound .. 0 he falls */
    bool fell, loses_feet;       /* no step catches him any more */
    bool pressed;                /* his blade stands against hers and goes no farther */
    bool has_hit;                /* in this move: one cut hurts once */
    int32_t parried_steps;       /* since his own parry threw a blade off; -1 never */
    /* the body */
    Vec3 hips, hips_mps;
    float face_rad, face_radps;   /* the hips */
    float chest_rad, chest_radps; /* against the hips */
    FighterLook look;
    FighterRun run;
    Vec2 lean, lean_ps; /* of the trunk in the world */
    FighterFoot foot[SIDE_COUNT];
    FighterSword sword;
    KatanaPose flight_ends; /* where he takes it from */
    float bends_m;          /* so much his arm lacked */
    float grip[SIDE_COUNT]; /* 0 the hand hangs .. 1 it is on the hilt */
    Stance stance;
    MovePose rests;       /* the posture he waits in, or is on his way to */
    Vec2 cut_to;          /* there his front foot comes down in a cut */
    bool foot_goes;       /* to cut_to, and stays there until the cut has run out */
    int32_t parts_left;   /* of this step */
    float steps_off_s;    /* so long a foot goes out of the way of her blade, whatever stops him */
    float eases_s;        /* he was held back; so long until he is where he would be */
    MovePose from, wants; /* where the phase began, in his own frame; where the hands go */
    KatanaPose wants_was; /* in the world, a part of a step ago */
    Rise rise;            /* and gets up again */
    bool rises;
    float risen_share; /* rise_share a part of a step ago */
    float risen_with;  /* seconds since his hand is on the hilt */
    Fall fall;         /* once he falls */
    float lands_mps;   /* the hardest of what met the ground in this step, as in Fall */
    Vec3 lands;
    Skeleton body; /* what comes of it all; prev as everywhere */
} Fighter;

typedef struct Fight {
    Fighter all[FIGHTERS_MAX];
    int32_t count;
    uint32_t seed, step;
    /* what met in the last step */
    FightEvent event[FIGHT_EVENTS_MAX];
    int32_t event_count;
    /* what touched in the last step: who's blade on whom's blade, body, hat */
    bool touches[MEETS_FINGERS + 1][FIGHTERS_MAX][FIGHTERS_MAX];
    int32_t held_back; /* parts of steps not taken because something would have gone into another */
} Fight;

void fight_begin(Fight *fight, uint32_t seed);
/* on his feet at `at`, on guard; returns his index */
int32_t fight_add(Fight *fight, const FighterMake *make, const Terrain *terrain, Vec2 at,
                  float face_rad);
/* one step of SIM_DT_S for all, each by his wish */
void fight_step(Fight *fight, const FighterWish wish[], const Terrain *terrain, float dt_s);
/* a force hurls him off his feet */
void fight_throw(Fight *fight, int32_t who, Vec3 mps, Vec3 radps);
/* he who lies gets to his feet again, and takes his sword up */
void fight_rise(Fight *fight, int32_t who, const Terrain *terrain, float lasts_s);
/* His sword is torn from him: after flight_s it sticks in the ground there. Until he has taken it
 * again his arms hang, and no move begins. */
void fight_disarm(Fight *fight, int32_t who, Vec3 sticks_at, float flight_s);
/* He draws it out and comes to his guard. False: the hilt is not within his reach, or he
 * still walks; let him stand within 0.45 m of it. */
bool fight_take(Fight *fight, int32_t who);
/* a force pushes him back on his feet, or off them */
void fight_push(Fight *fight, int32_t who, Vec2 mps);
bool fighter_is_free(const Fighter *fighter); /* a move that is wished for begins now */
/* from hips to hips where the outer third of his blade meets the other */
float fighter_reach_m(const Fighter *fighter);
/* so high over the ground are the hips of one who stands on guard */
float fight_hips_stand_m(const Fighter *fighter);
/* hers, where it hangs on her with his last wish */
Sheath fighter_sheath(const Fighter *fighter);
uint32_t fight_hash(const Fight *fight);
#endif
