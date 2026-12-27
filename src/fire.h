/* fire: open fires of wood: how much wood each still has, how wet the rain has made it, and so how
 * high it burns. Flames, embers and smoke are the picture's (look_fires.h). */
#ifndef FIRE_H
#define FIRE_H
#include <stdbool.h>
#include <stdint.h>

#include "vec.h"

#define FIRES_MAX 4
#define FIRE_LOG_KG 1.5f

typedef struct {
    Vec3 at;       /* the middle of its embers, metres in the world */
    float wide_m;  /* half its breadth */
    float up_m;    /* its embers lie so high on a stand (fire_stand.h); 0: on the ground */
    float full_kg; /* with so much wood it burns as high as it can */
    float wood_kg;
    float wet;    /* 0..1: how much of its heat goes into water */
    float burns;  /* 0 out .. 1 as high as it can; a new log flares above that */
    float hisses; /* 0..1: rain that turns to steam on it now */
    bool is_kept;      /* somebody lays on what it burns */
    bool is_for_night; /* lit at dusk, put out in the morning (fires_tend) */
    bool is_out;
    int32_t fed_steps; /* since the last log fell into it: that throws embers up */
} Fire;

typedef struct { /* zeroed: none */
    Fire all[FIRES_MAX];
    int32_t count;
} Fires;

/* Burning from now on, under the open sky. NULL: there are FIRES_MAX already. */
Fire *fires_add(Fires *fires, Vec3 at, float wide_m);
void fire_feed(Fire *fire); /* one log */
/* Lights and puts out those for the night. at_once: the clock has jumped, nobody saw it happen. */
void fires_tend(Fires *fires, float sun_z, bool at_once);
void fires_step(Fires *fires, float rain_mm_h, float dt_s);
uint32_t fires_hash(uint32_t hash, const Fires *fires); /* without any: `hash` itself */
#endif
