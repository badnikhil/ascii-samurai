/* look_fires: the fires near her and the bursts of sparks as the 3D picture needs them. The card
 * itself keeps and moves all that flies there (glr_fire.h); this says where it begins. */
#ifndef LOOK_FIRES_H
#define LOOK_FIRES_H
#include <stdint.h>

#include "fire.h"

struct LookFrom;
struct LookScene;

#define FIRES_SHOWN 4
#define FIRE_BURSTS 4 /* new ones in one picture */

/* so many places the card has for each kind, of all fires together; fire_step.glsl reads them too */
#define FIRE_SMOKE 16384
#define FIRE_FLAME 8192
#define FIRE_EMBER 4096
#define FIRE_SPARK 36864
#define FIRE_PARTICLES (FIRE_SMOKE + FIRE_FLAME + FIRE_EMBER + FIRE_SPARK)

typedef struct {
    Vec3 at; /* the middle of its embers, from the origin */
    float wide_m;
    float burns;  /* 0..1, a little above it with a new log */
    float steams; /* 0..1: rain on it */
    float roof_m; /* it is in a room, and nothing of it goes higher over it; 0: in the open */
    float bursts; /* 0..1: a log fell into it: that throws embers up */
} LookFire;

typedef struct { /* what a blade throws up where it meets something hard */
    Vec3 at;     /* from the origin */
    Vec3 mps;    /* the way and speed of the fastest */
    int32_t count;
    bool is_wood; /* splinters: they do not glow */
} LookBurst;

typedef struct {
    LookFire fire[FIRES_SHOWN];
    int32_t fire_count;
    int32_t stand_first, stand_count; /* what they stand on: indices of LookScene.things */
    LookBurst burst[FIRE_BURSTS]; /* those of the steps since the last picture */
    int32_t burst_count;
    int32_t step, new_steps; /* of the simulation; and so many since the last picture */
} LookFires;

/* The fires of the sim, each as a lamp of the set, numbered from `lamps` on: returns how many the
 * set has then. Before look_lamps_collect. */
int32_t look_fires_collect(struct LookScene *look, const struct LookFrom *from, int32_t lamps);
void look_fires_add(LookFires *fires, LookFire fire); /* one that the sim does not know */
void look_fires_burst(LookFires *fires, LookBurst burst);
#endif
