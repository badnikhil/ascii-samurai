/* hero_sword: her katana: drawing it, cutting, putting it away. The attack key gives the next cut
 * after the one before, the sheathe key shakes the blade off and puts it away; hips, shoulders and
 * hands follow one after the other, and her legs go on walking under it.
 *
 * In a step: hero_sword_step decides what she does, hero_sword_stance is what her trunk and feet do
 * for it (the gait takes that in), and with her body in its place hero_sword_hold puts the sword
 * and her arms where they belong. The moves are tables in hero_sword_moves.c.
 *
 * In a cut the blade meets what stands and lies in its way (blade_strike.h): it is stopped, thrown
 * back, slowed down, or sticks in it for a moment. Whatever else is cut reads HeroSword.cut. */
#ifndef HERO_SWORD_H
#define HERO_SWORD_H
#include <stdbool.h>
#include <stdint.h>

#include "blade_strike.h"
#include "cut.h"
#include "hero_gait.h"
#include "hero_sword_moves.h"
#include "input.h"
#include "skeleton.h"
#include "terrain.h"
#include "vec.h"

/* a katana of 1.02 m */
#define BLADE_M 0.71f /* guard to tip */
#define HILT_M 0.31f
#define SWORD_MASS_KG 1.1f
#define SWORD_BALANCE_M 0.14f /* its centre of mass, ahead of the guard */

/* HeroSword.grip_rad for a cut: her wrist is the least bent on guard */
#define CUTS_GRIP_RAD 0.44f

#define SWORD_TRAIL_STEPS 31 /* half a second */
/* A cut has 82 to 136 J. When she turns round under one the speed of her body adds to it, but not
 * to the blow. */
#define BLOW_MAX_J 150.0f

/* What the steel passed over in the last step: the blade was the line from prev_base to prev_tip
 * and is the line from base to tip, both exactly BLADE_M long; prev_ is where the step before
 * ended, so there are no gaps. In between it turned evenly, by up to 32 degrees: ask for what
 * lies between the two lines, not on them. */
typedef struct {
    Vec3 base, tip, prev_base, prev_tip; /* at the guard and at the point */
    Vec3 edge;                           /* unit, at right angles to the blade: where it cuts */
    float tip_mps;                       /* over the ground */
    float energy_j; /* of the whole sword; more than BLOW_MAX_J when she turns round under a cut */
    bool cutting;   /* a cut, and the edge goes first: not the way back or to the next one */
} SwordSweep;

typedef struct {    /* the ground under her, for a cut that runs along it */
    Vec3 up;        /* unit, at right angles to it */
    float nearer_m; /* along that her shoulders are so much less far from it than upright */
} SwordGround;

typedef struct { /* the sheath: its mouth and the way the blade lies in it */
    Vec3 mouth, to_tip;
} Sheath;

/* the last key, pressed while a cut was under way: it comes after the cut */
typedef enum { WISH_NONE, WISH_CUT, WISH_SHEATHE, WISH_LOW_CUT, WISH_PARRY } SwordWish;

typedef struct { /* what the sword is moved among; without colliders or bodies: NULL */
    const Terrain *terrain;
    const Colliders *colliders;
    Bodies *bodies;
    float blunt; /* 0: a keen edge; see BladeWay */
} SwordSurroundings;

typedef struct { /* her right arm from the shoulder to the sword, each part against the one before */
    Vec3 upper;     /* unit: the way of the upper arm, against her chest */
    float bent_rad; /* the elbow, 0 straight */
    BodyAxes sword; /* against the forearm: what its twist and the wrist do */
} SwordArm;
typedef struct { /* how fast its joints turn, rad/s */
    float shoulder, elbow, wrist;
} ArmSpeed;

typedef struct {
    const SwordMove *moves; /* all that she can; NULL: SWORD_MOVES */
    SwordMoveId move;
    float time_s; /* in its table; it begins before 0 when there is a long way to go to it */
    float began_s, gather_s;
    bool begun;     /* in this very step */
    bool steps_in;  /* no key carries her: in a learnt cut her front foot lands with the blow */
    float waited_s; /* for room, in vain */
    SwordWish wish;
    SwordMoveId next_learnt; /* cut, on guard too; MOVE_SHEATHED: none was yet */
    bool mows_back;          /* the next low cut comes from her left */
    /* The move's postures and, dying away, what she did as it began. Angles in radians. */
    float channel[SWORD_CHANNELS], rate[SWORD_CHANNELS];
    float left_over[SWORD_CHANNELS], left_over_rate[SWORD_CHANNELS];
    /* the same for the sword itself, against her chest */
    SwordHold held, held_before;
    SwordArm arm;
    ArmSpeed arm_radps;
    Vec3 way, way_rate, turn, turn_rate;
    SwordGround ground;
    float grip_rad;   /* how her fingers go over the hilt: so far round it from the edge */
    float left_busy;  /* 0..1: her left hand is off the sheath, at something else; set outside */
    float raised_rad; /* the point, on guard, above where the table has it */
    float kick;       /* 1/s; see PRESS_KICK */
    /* what the blade met */
    float pace;              /* of the table's 1: how fast the blow goes on after it lost energy */
    float stuck_s;           /* for so long the blade still sticks in something; 0: it is free */
    Vec3 stuck_at;           /* held.base as it got stuck */
    bool blow_is_over;       /* before its time: from the next step on she takes the blade back */
    ColliderId inside;       /* the blade is on its way through this, or COLLIDER_NONE */
    BladeStrike last_strike; /* for the drawing */
    int32_t steps_since_strike;
    /* in the world */
    SwordSweep sweep;
    BladeCut cut; /* its cutting part, with the energy that solid things left it */
    BodyAxes axes, prev_axes;
    Sheath sheath, prev_sheath;
    float best_tip_mps;               /* in the last cut */
    Vec3 trail[SWORD_TRAIL_STEPS][2]; /* base and tip after the last steps, a ring */
    float trail_mps[SWORD_TRAIL_STEPS];
    bool trail_cuts[SWORD_TRAIL_STEPS];
    int32_t trail_head; /* the newest */
} HeroSword;

static inline const SwordMove *hero_sword_move(const HeroSword *sword, SwordMoveId id) {
    return &(sword->moves ? sword->moves : SWORD_MOVES)[id];
}
/* in its sheath at her side; no matter what was before, but for `moves` */
void hero_sword_put_on(HeroSword *sword, const Skeleton *body);
/* one step of what she does with it; `running`: her legs do. Of both keys in the same step the
 * attack key counts. */
void hero_sword_step(HeroSword *sword, const Input *in, bool running, float dt_s);
/* how far she steps into the cut that begins in this step, if she stands; 0 for no step */
float hero_sword_step_m(const HeroSword *sword);

/* from the key on until the blow is over */
bool hero_sword_in_cut(const HeroSword *sword);
/* how far her hands will come before her in the cut under way, counted from now; all 0 when they
 * are there already, and without a cut */
SwordReach hero_sword_reach(const HeroSword *sword);
/* After hero_sword_step: there is no room yet, so the blow, or the hilt on its way out of the
 * sheath, does not begin in this step; the cut out of the draw gives way to a raised one. Unless
 * she makes room, going this fast towards it or away, she does not wait for long. */
void hero_sword_wait(HeroSword *sword, float goes_mps);
HeroStance hero_sword_stance(const HeroSword *sword);
/* after the gait's step: the sword, with its tip above the ground, as far as what is in its way
 * lets it, then her arms to it */
void hero_sword_hold(HeroSword *sword, Skeleton *body, const SwordSurroundings *around, float dt_s);

/* Instead of hero_sword_step and hero_sword_hold, when a fight moves her: the sword is there, and
 * only its way since the last step is noted. flashes: it leaves its arc, as a cut does. */
void hero_sword_follow(HeroSword *sword, const Skeleton *body, Vec3 guard, const BodyAxes *axes,
                       bool flashes);

/* between the last two steps, for the drawing */
SwordHold hero_sword_at(const HeroSword *sword, float alpha);
Sheath hero_sheath_at(const HeroSword *sword, float alpha);
float hero_sword_channel_at(const HeroSword *sword, int32_t channel, float alpha);
/* kinetic energy of a sword whose guard and tip move like that */
float sword_energy_j(Vec3 base_vel, Vec3 tip_vel);
uint32_t hero_sword_hash(const HeroSword *sword);
#endif
