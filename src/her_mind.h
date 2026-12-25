/* her_mind: how she fights. She keeps just out of his reach and waits; she reads the wind-up of his
 * cut, throws it off or steps out of its way, and cuts into the opening. She knows of the others
 * only what she sees, and that a moment late. Nothing of it is written down beforehand: she wins
 * because she sees sooner and errs less. */
#ifndef HER_MIND_H
#define HER_MIND_H
#include "clock.h"
#include "fighter.h"
#include "rng.h"

#define HER_MIND_SEES 16 /* steps of the past; her eyes and nerves take less */

typedef struct { /* what she saw of one at a moment */
    Vec3 hips;
    FighterMove move;
    FighterPhase phase;
    float left_s; /* of the phase */
    bool fell;
} Seen;

typedef enum { ANSWER_NONE, ANSWER_PARRY, ANSWER_ASIDE, ANSWER_BACK } HerAnswer;

typedef struct {
    Rng rng;
    Seen seen[HER_MIND_SEES][FIGHTERS_MAX]; /* a ring */
    int32_t now;
    int32_t at;       /* whom she faces, -1: nobody is left */
    HerAnswer answer; /* to the cut that comes */
    float aside;      /* and to which side, +1 her left */
    float patient_s;  /* until she cuts first */
    float turns_s;    /* until she circles the other way */
    float circles;
    FighterPosture posture;
} HerMind;

void her_mind_begin(HerMind *mind, uint32_t seed);
void her_mind_step(HerMind *mind, const Fight *fight, int32_t who, FighterWish *wish, float dt_s);
uint32_t her_mind_hash(const HerMind *mind);
#endif
