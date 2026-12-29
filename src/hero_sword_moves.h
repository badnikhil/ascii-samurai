/* hero_sword_moves: what she can do with the sword, as tables: each move is a few postures and when
 * she is in them. hero_sword.c runs them.
 *
 * How a posture is written down: every cut lies in a plane through the line she faces along. Look
 * at her from behind, as at a clock: `from_deg` says which side of the dial the cut comes from, 0
 * her right, 90 above, 180 her left, 270 below. In that plane an angle is counted from straight
 * ahead towards that side, so a cut always goes from large angles to small ones, and the edge
 * leads. */
#ifndef HERO_SWORD_MOVES_H
#define HERO_SWORD_MOVES_H
#include <stdbool.h>
#include <stdint.h>

#include "skeleton.h"
#include "vec.h"

#define RAD_PER_DEG (PI_F / 180)

typedef enum {
    /* where the sword is, for the postures of the free sword */
    SWORD_ARM,   /* degrees in the plane, of the right hand from between the shoulders */
    SWORD_REACH, /* metres from there to that hand */
    SWORD_BLADE, /* degrees in the plane, of the blade */
    /* her trunk, against the way she faces; to the left is above 0 */
    SWORD_PELVIS, /* degrees */
    SWORD_CHEST,  /* degrees */
    SWORD_LEAN,   /* tangent, forward */
    SWORD_SINK,   /* metres the hips go down */
    SWORD_SPLIT,  /* metres the right foot is ahead of the left, when she stands */
    /* her hands: 0 they do what they do in walking, 1 they are there */
    SWORD_RIGHT,      /* on the hilt below the guard */
    SWORD_LEFT,       /* on the hilt at its end */
    SWORD_LEFT_MOUTH, /* the left one on the mouth of the sheath */
    /* the sheath */
    SWORD_SHEATH_TURN, /* 0 as she wears it .. 1 drawn back and laid flat */
    SWORD_OUT,         /* metres of the blade out of it, while the blade is in line with it */
    SWORD_CHANNELS
} SwordChannel;

typedef struct {
    float at_s; /* since the move began */
    float channel[SWORD_CHANNELS];
} SwordKey;

typedef enum {
    MOVE_SHEATHED,
    MOVE_GUARD, /* the blade before her, both hands: standing and walking */
    MOVE_CARRY, /* the blade behind her in the right hand: running */
    MOVE_DRAW,
    MOVE_DRAW_CUT, /* the draw goes over into it: nukitsuke */
    MOVE_FALLING_CUT,
    MOVE_RISING_CUT,
    MOVE_RUNNING_CUT,
    MOVE_SHAKE_OFF, /* the blood off the blade */
    MOVE_SHEATHE,
    MOVE_LOW_CUT,    /* level, below her knees, from her right */
    MOVE_LOW_RETURN, /* and back, as one mows */
    /* the next three only when she learnt them (hero_sword_learn.h): SWORD_MOVES has nothing */
    MOVE_LEFT_CUT,     /* aslant as the falling cut, from her left shoulder */
    MOVE_OVERHEAD_CUT, /* straight down */
    MOVE_HIGH_PARRY,   /* the blade high and across before her */
    MOVE_SADDLE_CUT,   /* riding: one hand, level, out to the right of the horse */
    MOVE_LOW_FINISH,   /* the blade low at her right, the left hand at the sheath: while what she
                          cut still falls */
    MOVE_RAISED,       /* one hand, straight up to the sky: as long as the key is held */
    MOVE_SWEEPS_RAIN,  /* one hand, from over her left shoulder down and out to her right, where
                          it stays as long as the key is held */
    MOVE_POINTS,       /* one hand, from the sky down to what is ahead: a bolt comes where the
                          blade points (sim_storm.c) */
    MOVE_COUNT
} SwordMoveId;

typedef struct { /* how the sword is held: axes.fwd to the tip, axes.up out of the edge */
    Vec3 base;
    BodyAxes axes;
} SwordHold;

#define MOMENT_S (1.0f / 120)
typedef struct {    /* recorded: it stands for the first channels, SWORD_ARM to SWORD_LEAN */
    SwordHold hold; /* against her chest */
    float pelvis_rad, chest_rad, lean;
} SwordMoment;

typedef struct { /* her hands go forward: so far from the middle of her, and from when until when */
    float far_m, from_s, to_s;
} SwordReach;

typedef struct {
    const char *name; /* for the panel */
    const SwordKey *keys;
    int32_t count;
    int32_t cut_key; /* the cut ends in this one; 0: no cut */
    float from_deg;
    bool in_line;   /* the blade slides in its sheath */
    float gather_s; /* what she did before goes over into this in so long */
    float over_s;   /* so long after it began `then` comes by itself; itself: she stays */
    SwordMoveId then;
    SwordMoveId waits_in; /* before `then`, while what she cut falls; 0: she stays as she is */
    SwordMoveId next; /* what the attack key gives after it */
    float lands_s;    /* above 0: then her right foot comes down ahead, unless a key carries her */
    float step_m;     /* she steps so far forward as it begins, if she stands */
    SwordReach reach;
    /* Not 0: the plane is level however she bends, and so far below her shoulders. The point then
     * hangs lower than the hands, by this share of the blade's length. */
    float hands_low_m, point_low;
    const SwordMoment *moment; /* NULL, or one for every MOMENT_S since the move began */
    int32_t moments;
} SwordMove;

#define POINT_IS_DOWN_S 0.42f /* into MOVE_POINTS: then the bolt comes */
extern const SwordMove SWORD_MOVES[MOVE_COUNT];
#endif
