/* horse_jump: the ridden horse leaps over what is low and lies across its way. Cantering or galloping
 * it looks along its way for a fence, a trunk, a bucket or a narrow stream, sets its last strides so
 * that both hind hooves push at the right place, and flies: from then on nothing but its speed and
 * its weight says where it is, until its fore hooves are down. What it cannot clear it does not
 * enter: it slides to a stop before it. */
#ifndef HORSE_JUMP_H
#define HORSE_JUMP_H
#include <stdbool.h>

typedef enum {
    HORSE_JUMP_NOT,
    HORSE_JUMP_GATHERS, /* its last strides before it */
    HORSE_JUMP_FLIES,
    HORSE_JUMP_LANDS /* until its hind hooves have followed */
} HorseJumpDoes;

typedef struct {
    HorseJumpDoes does;
    float since_s;     /* it does that */
    float takes_off_s; /* GATHERS: until its hooves leave the ground */
    float up_mps;      /* as they leave it */
    float air_s;       /* so long it will fly, over level ground */
    bool is_sure;      /* it has seen what lies there and will clear it */
    bool refuses;      /* it slides to a stop */
} HorseJump;

typedef struct { /* what lies across its way, metres from the middle of its trunk */
    float from_m, to_m;
    float up_m; /* over the ground there; 0: water */
} HorseHurdle;

typedef struct {
    float up_mps, air_s;
    float rise_m; /* at its highest */
} HorseArc;

#define HORSE_CLEARS_M 1.30f /* nothing higher: nearly as high as its withers */

/* the lowest leap at that speed that brings its folded legs over all of the hurdle */
HorseArc horse_jump_arc(const HorseHurdle *hurdle, float speed_mps);

/* 0 as it takes off .. 1 as it lands */
static inline float horse_jump_share(const HorseJump *jump) {
    const float share = jump->air_s > 0 ? jump->since_s / jump->air_s : 0;
    return share < 1 ? share : 1;
}
#endif
