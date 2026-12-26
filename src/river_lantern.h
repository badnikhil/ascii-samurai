/* river_lantern: small paper lanterns afloat on the rivers. Each is a raft of a quarter of a
 * kilogram: the current takes it along and turns it where one side of it runs faster than the
 * other, the wind pushes its paper, it bobs, rubs along banks and stones, is caught in the still
 * water behind a stone and gets free when that water swings. Rain, or a wave over its rim, puts
 * it out; then it floats on in the dark. */
#ifndef RIVER_LANTERN_H
#define RIVER_LANTERN_H
#include <stdbool.h>
#include <stdint.h>

#include "bodies.h"
#include "colliders.h"
#include "rain.h"
#include "terrain.h"
#include "vec.h"
#include "wind.h"

#define LANTERNS_MAX 12
#define LANTERN_RAFT_M 0.22f  /* its side */
#define LANTERN_PAPER_M 0.17f /* the same of the box on it */
#define LANTERN_HIGH_M 0.235f /* the raft with its paper */
#define LANTERN_DRAFT_M 0.005f

typedef enum {
    LANTERN_NONE,
    LANTERN_IN_HAND, /* somebody else says where it is */
    LANTERN_AFLOAT
} LanternState;

typedef struct { /* what runs round it: at the four posts of the land about it */
    int32_t col, row;
    float level_m[4];
    Vec2 mps[4];
} LanternWater;

typedef struct {
    LanternState state;
    Vec3 at, prev; /* the middle of its raft */
    Vec3 mps;
    float turn_rad, prev_rad, turn_radps;
    bool burns;
    float glow, prev_glow; /* 0..1, after the flame */
    float wet_mm;          /* rain on it so far */
    float takes_mm;        /* so much puts it out */
    LanternWater water;
} RiverLantern;

typedef struct {
    RiverLantern all[LANTERNS_MAX];
    uint32_t made; /* so far: the next one takes the place of the oldest */
} RiverLanterns;

typedef struct {
    const Terrain *terrain;
    const Colliders *colliders;
    const WindField *wind;
    const Rain *rain;
    const Bodies *bodies; /* what fell into the water in this step makes waves */
    double time_s;
    Vec2 her_m;
} LanternAround;

/* A new one, dark. Its number in all[]. */
int32_t river_lantern_make(RiverLanterns *lanterns, Vec3 at, float turn_rad);
void river_lantern_kindle(RiverLantern *lantern);
/* onto the water, with that speed */
void river_lantern_let_go(RiverLantern *lantern, Vec2 mps);
void river_lanterns_step(RiverLanterns *lanterns, const LanternAround *around, float dt_s);
uint32_t river_lanterns_hash(const RiverLanterns *lanterns);

/* how deep the river is there, below 0 on its banks; out_level_m may be NULL */
float river_depth_m(const Terrain *t, Vec2 at_m, float *out_level_m);
#endif
