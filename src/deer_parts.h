/* deer_parts: between deer.c, which moves the herd, and deer_mind.c, which notices and decides. For
 * these two only. */
#ifndef DEER_PARTS_H
#define DEER_PARTS_H
#include "deer.h"

#define DEER_ALARM_MOST 2.0f
#define SAFE_M 60.0f /* so far they run */
#define FAR_FROM_PLACE_M 7.0f
#define STEEPEST 0.60f /* rise over run they still climb */

typedef struct { /* the herd as it was at the start of the step: all decide by the same */
    DeerMood mood[DEER_MAX];
    float mood_s[DEER_MAX];
    Vec2 at_m[DEER_MAX], feared_m[DEER_MAX];
} Seen;

typedef struct {
    DeerHerd *herd;
    const DeerSurroundings *around;
    const Bodies *bodies;
    Seen seen;
} Moment;

void deer_mind_step(const Moment *now); /* what each of them notices, then what it does about it */
void deer_change_to(DeerHerd *herd, Deer *deer, DeerMood mood);
/* each has its own place round the middle of the herd */
Vec2 deer_place_in_herd(const DeerHerd *herd, Vec2 middle_m, int32_t self);

static inline Vec2 at_of(const Deer *deer) {
    return (Vec2){ deer->body.pos.x, deer->body.pos.y };
}
#endif
