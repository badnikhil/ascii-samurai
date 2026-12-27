/* fight_moves: where the hands want the sword in a move, and how hips and trunk go with it. A wish,
 * not a path: how the sword really goes is up to its mass, the hands and what it meets
 * (fight_steel.h).
 *
 * Places are counted from the neck, level, ahead the way he faces, for arms as long as hers. */
#ifndef FIGHT_MOVES_H
#define FIGHT_MOVES_H
#include "vec.h"

typedef enum {
    MOVE_NONE,       /* on guard */
    MOVE_CUT_RIGHT,  /* from his right shoulder down to the left */
    MOVE_CUT_LEFT,   /* from the left shoulder down to the right */
    MOVE_CUT_DOWN,   /* straight from above */
    MOVE_CUT_ACROSS, /* level, from his right to the left */
    MOVE_CUT_RISING, /* from low at the right upwards to the left */
    MOVE_THRUST,
    MOVE_PARRY, /* the blade goes where the other's comes; at the right moment it throws it off */
    FIGHTER_MOVES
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

typedef enum {                 /* where every move begins and ends; between them he is still */
               POSTURE_MIDDLE, /* chudan: the end of the hilt at the navel, the point at the other's
                                  throat */
               POSTURE_HIGH,   /* hasso: upright beside the right shoulder */
               POSTURE_HIDDEN, /* waki: behind the right hip, its length not to be seen */
               POSTURE_LOW,    /* gedan: the point at his knees */
               POSTURE_COUNT
} FighterPosture;

typedef struct {
    Vec3 guard, fwd, edge;     /* edge: out of it */
    float hips_rad, chest_rad; /* turned to the left against the way he faces; the chest too */
    float ahead, down_m;       /* the trunk leans so far (tangent); the hips sink */
} MovePose;

/* seconds for her; the parry has no THROUGH */
float move_phase_s(FighterMove move, FighterPhase phase);
MovePose move_posture(FighterPosture posture);
/* share 0..1 of the phase. `from`: the pose at the beginning of a WIND_UP or RECOVER; `to`: the
 * posture he comes back to */
MovePose move_pose(FighterMove move, FighterPhase phase, float share, const MovePose *from,
                   const MovePose *to);
MovePose move_between(const MovePose *a, const MovePose *b, float t);
#endif
