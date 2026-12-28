/* hooves: how the four legs of deer and horse are numbered, and their joints. */
#ifndef HOOVES_H
#define HOOVES_H
#include <stdbool.h>
#include <stdint.h>

typedef enum { HOOF_LEFT_HIND, HOOF_LEFT_FORE, HOOF_RIGHT_HIND, HOOF_RIGHT_FORE, HOOF_COUNT } Hoof;

/* where the legs are joined to the body, and their joints from there down */
typedef enum { LEG_ROOT, LEG_UPPER, LEG_LOWER, LEG_FETLOCK, LEG_HOOF, LEG_JOINTS } LegJoint;

static inline bool hoof_is_fore(int32_t hoof) {
    return hoof == HOOF_LEFT_FORE || hoof == HOOF_RIGHT_FORE;
}
static inline float hoof_side(int32_t hoof) { /* 1 left, -1 right */
    return hoof <= HOOF_LEFT_FORE ? 1.0f : -1.0f;
}
#endif
