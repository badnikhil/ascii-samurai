/* water_knocker: a shishi-odoshi. A thin stream runs from a spout into a bamboo tube on an axle,
 * closed a little behind it and heavy at its tail. The water that gathers moves the centre of mass
 * over the axle: the tube tips, pours itself out, swings back, and its tail knocks on a stone.
 * Nothing in it keeps time: the rhythm is that of the weights, and rain makes the stream swell.
 *
 * Angles are those of the tube against level, its mouth up above 0. Along the tube is counted from
 * the axle, towards the mouth above 0. */
#ifndef WATER_KNOCKER_H
#define WATER_KNOCKER_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "vec.h"

#define KNOCKER_TAIL_M 0.52f /* the axle to the end that knocks */
#define KNOCKER_LIP_M 0.50f  /* to the lower lip of its mouth, which is cut aslant */
#define KNOCKER_RADIUS_M 0.048f
#define KNOCKER_REST_RAD 0.42f    /* the tail lies on the stone */
#define KNOCKER_DOWN_RAD (-0.62f) /* the frame stops it */
#define KNOCKER_AXLE_UP_M 0.42f   /* over the ground */
#define KNOCKER_SPOUT_UP_M 0.86f  /* the end of the spout, the same */
#define KNOCKER_DROPS 32

typedef struct { /* water on its way from the lip down, or thrown up again where that came down */
    Vec3 at, prev, vel;
    float kg; /* 0: none */
} KnockerDrop;

typedef struct { /* what the tail or the frame got in this step */
    float mps;   /* the speed they met with; 0: they did not */
    Vec3 at;
} KnockerBlow;

typedef struct {
    bool is_there;
    Vec3 axle;    /* metres in the world */
    Vec2 way;     /* unit, over the ground from the axle to the mouth */
    float pond_m; /* the height of the water under its mouth */
    float turn_rad, prev_rad, turn_radps;
    float water_kg;    /* in the tube */
    float stream_kgps; /* from the spout */
    KnockerDrop drops[KNOCKER_DROPS];
    uint32_t dropped;  /* since the start: the next one is drops[dropped % KNOCKER_DROPS] */
    float at_lip_kg;   /* over the lip and not yet a drop */
    float lip_mps;     /* and so fast */
    int32_t lip_steps; /* until the next drop leaves it */
    bool was_held;
    float held_rad; /* how it leant as the hand took hold of it */
    /* of this step alone */
    KnockerBlow stone, frame, steel;
    float landed_kg; /* came down in the pond, at `landed_at` */
    Vec3 landed_at;
} WaterKnocker;

typedef struct {         /* a blade, or anything else as straight and as sure of its way */
    Vec3 from[2], to[2]; /* its ends, before the step and after it */
} KnockerRod;

typedef struct {
    float rain_mm_h;
    const KnockerRod *rod; /* NULL: nothing near it */
    bool is_held;          /* a hand on it ... */
    float held_m;          /* ... here along the tube */
} KnockerAround;

void water_knocker_set_up(WaterKnocker *knocker, Vec3 foot, Vec2 way, float pond_m);
void water_knocker_step(WaterKnocker *knocker, const KnockerAround *around, float dt_s);
uint32_t water_knocker_hash(const WaterKnocker *knocker);

/* the most water it can hold leaning like that */
float knocker_holds_kg(float turn_rad);
/* where the middle of so much water in it lies along the tube */
float knocker_water_at_m(float water_kg, float turn_rad);

/* a place of the tube: along it, and up at right angles to it */
static inline Vec3 knocker_place(const WaterKnocker *k, float turn_rad, float along_m, float up_m) {
    const float c = cosf(turn_rad), s = sinf(turn_rad), out = along_m * c - up_m * s;
    return (Vec3){ k->axle.x + k->way.x * out, k->axle.y + k->way.y * out,
                   k->axle.z + along_m * s + up_m * c };
}
#endif
