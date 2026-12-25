/* fall_flow: the ways the water of the fall takes, worked out once from the rock. The width of the
 * lip is parted into lanes. In each the water glides over the edge, falls freely (v = sqrt(2 g h)),
 * strikes whatever column stands in its way and is thrown out from there, until it is in the pool.
 * Whoever shows, hears or feels the water asks here where it is so long after it came to the lip.
 */
#ifndef FALL_FLOW_H
#define FALL_FLOW_H
#include "fall_rock.h"

#define FALL_LANES 64
#define FALL_MOMENTS 128          /* of each lane */
#define FALL_MOMENT_S (1 / 48.0f) /* apart: 2.7 s in all */
#define FALL_BEFORE_LIP_M 0.35f   /* the lanes begin so far above the edge */
#define FALL_STRIKES_MAX 48

typedef struct { /* water strikes rock there */
    Vec3 at;     /* metres from the lip, x and y as in the world */
    float mps;   /* down */
    float share; /* of all the water */
} FallStrike;

typedef struct {
    /* metres from the lip, x east and y north; broken: 0 a clear sheet .. 1 white all through */
    struct {
        Vec3 at;
        float broken;
    } way[FALL_LANES][FALL_MOMENTS];
    float share[FALL_LANES];              /* of the water; all together 1 */
    float lands_s[FALL_LANES];            /* when it is in the pool */
    FallStrike strikes[FALL_STRIKES_MAX]; /* on ledges */
    int32_t strike_count;
    Vec3 foot;        /* the middle of where it lands, from the lip */
    float level_m;    /* of the stream over the edge, from the lip */
    float lip_mps;    /* how fast it goes over the edge */
    float lip_deep_m; /* how deep it is there */
    float whole_m;    /* so far down the sheet stays whole */
} FallFlow;

void fall_flow_make(FallFlow *flow, const Waterfall *fall, const FallRock *rock);
/* metres per second down after a free fall of h metres */
static inline float fall_speed_mps(float h_m) {
    return sqrtf(2 * 9.80665f * h_m);
}
#endif
