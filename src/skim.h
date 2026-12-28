/* skim: she skips stones. The interact key: she goes to the nearest loose stone at the water, bends
 * down and picks it up. With a stone in her hand the throw key makes her wind up, the longer it is
 * held the further and faster, and to let it go throws it, level and spinning, where she looks. A
 * short press is a weak toss that comes down steeply; held for too long her arm gets tired and the
 * stone tilts. What the stone then does on the water is skim_flight.h. */
#ifndef SKIM_H
#define SKIM_H
#include <stdbool.h>
#include <stdint.h>

#include "input.h"
#include "skim_flight.h"
#include "skim_pose.h"
#include "skim_shore.h"

struct Sim;

#define SKIM_TOUCHES 24
#define SKIM_RINGS_LAST_S 14.0f

typedef enum {
    SKIM_IDLE, /* or on her way back to it */
    SKIM_GOES,
    SKIM_BENDS,
    SKIM_HOLDS,
    SKIM_WINDS,
    SKIM_FLINGS
} SkimDoes;

typedef struct { /* where a stone met the water */
    Vec3 at;
    Vec2 mps;       /* its way over the water, as it came in */
    float energy_j; /* what it left there */
    uint32_t step;  /* of the clock */
    bool sank;
} SkimTouch;

typedef struct {
    LooseStones shore;
    SkimDoes does;
    float since_s;
    LooseStone wanted; /* that she goes for, or has in her hand */
    bool has_stone;    /* in her hand */
    float held_s;      /* the throw key */
    SkimPose pose;
    Vec2 way; /* that she throws: a unit vector */
    Vec2 thrown_from;
    float watch_s; /* so long the camera still looks there */
    bool flies;
    float flown_s;
    SkimFlight flight;
    Vec3 flight_was; /* a step ago */
    int32_t thrown;
    SkimTouch touches[SKIM_TOUCHES]; /* the newest ones, a ring */
    uint32_t touched;                /* since the start */
} Skim;

/* From the winding up until the rings have gone out a little: the way she throws, for a camera that
 * wants all of it in the picture. */
bool skim_is_watched(const Skim *skim, Vec2 *out_way);

typedef struct { /* what a throw is, from how long it was wound up */
    float speed_mps, rise_rad, attack_rad, roll_rad, spin_radps;
} SkimThrow;
SkimThrow skim_throw_for(float held_s, uint32_t chance);
float skim_wound(float held_s); /* 0..1 */

/* before anything reads the keys: what is left of them for her */
Input sim_skim_decide(struct Sim *sim, const Input *in);
/* with her body in its place: the stone leaves her hand, flies and meets the water */
void sim_skim_step(struct Sim *sim);
/* the level of still water over a place, or SKIM_NO_WATER */
float skim_water_at_m(const struct Sim *sim, Vec2 at_m);
uint32_t skim_hash(const Skim *skim);
#endif
