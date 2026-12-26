/* hero_sword_learn: her moves with the sword as real swordsmen made them. From recorded clips it
 * takes what sword, hips and breast did, and puts it into the table of her moves; what she does
 * with her feet, and when a key counts, stays as it is there. */
#ifndef HERO_SWORD_LEARN_H
#define HERO_SWORD_LEARN_H
#include "hero_sword_moves.h"

typedef struct {
    SwordMove move[MOVE_COUNT]; /* SWORD_MOVES, but for what was learnt */
    SwordMoment *moment;        /* owned: of all of them */
} SwordLessons;

/* NULL when a clip is not there (said once on stderr) or no memory is left: then she goes on with
 * SWORD_MOVES. */
SwordLessons *hero_sword_learn(void);
void hero_sword_forget(SwordLessons *lessons); /* NULL is fine */
#endif
