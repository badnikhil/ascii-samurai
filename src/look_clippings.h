/* look_clippings: the cut tops of the grass, as the 3D picture needs them. */
#ifndef LOOK_CLIPPINGS_H
#define LOOK_CLIPPINGS_H
#include "clippings.h"

#define LOOK_PILES 4096 /* power of two */

typedef struct { /* as clippings.glsl reads it */
    Vec3 at;     /* its middle, from LookScene.origin */
    Vec3 way;    /* unit, from the cut end to the tip */
    float length_m;
    float dryness; /* 0 fresh .. 1 hay */
    float lies;    /* 0 in the air .. 1 on the ground for a moment */
    float shown;   /* 1 .. 0, once it has gone under in a heap */
} LookPiece;

typedef struct {
    LookPiece *pieces; /* owned */
    int32_t count;
    uint8_t lying[LOOK_PILES]; /* of those shown, by ground cell: a scratch of collect */
} LookClippings;

MUST_CHECK bool look_clippings_init(LookClippings *look); /* false: out of memory */
void look_clippings_shutdown(LookClippings *look);
typedef struct {
    Vec3 origin;
    float before_s; /* the picture is that much older than the sim */
    double calendar_day;
} LookMoment;
void look_clippings_collect(LookClippings *look, const Clippings *clippings,
                            const LookMoment *moment);
#endif
