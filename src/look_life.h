/* look_life: koi and fireflies as the 3D picture needs them: where each one is at the moment of
 * the frame, and the light that the fireflies throw on what is round them. Plain data; glr_life
 * draws it. */
#ifndef LOOK_LIFE_H
#define LOOK_LIFE_H
#include <stdbool.h>
#include <stdint.h>

#include "fireflies.h"
#include "koi.h"
#include "koi_catch.h"
#include "mat4.h"
#include "vec.h"

struct Sim;

typedef struct { /* as koi.glsl reads it */
    Vec4 at;     /* the middle of the body from the origin, z below the surface; w: heading */
    Vec4 shape;  /* length, bend, where the tail is in its beat, how hard it beats */
    Vec4 looks;  /* KoiVariety, a number of its own 0..1 */
} LookKoi;

typedef enum {             /* the names that breeders give the colours; as in koi.glsl */
               KOI_KOHAKU, /* white with red */
               KOI_OGON,   /* gold all over */
               KOI_SANKE,  /* white with red and some black */
               KOI_SHOWA,  /* black with red and white */
               KOI_UTSURI, /* black and white */
               KOI_VARIETIES
} KoiVariety;

#define LOOK_FLY_LIGHT_COLS 128 /* the lit square of ground round her, in LOOK_FLY_LIGHT_CELL_M */
#define LOOK_FLY_LIGHT_CELL_M 0.25f

typedef struct { /* her hand in the water, and what it takes out of it */
    bool has_fish;
    LookKoi fish; /* at: from the origin, z too */
    Vec4 nose;    /* unit: the way it points */
    Vec4 drops[CATCH_WATER_DROPS]; /* place from the origin; w: size */
    int32_t drop_count;
    Vec4 dip; /* the water over her hand: x, y, radius, how much of it; 0: none */
} LookCatch;

typedef struct {
    LookCatch taken;
    LookKoi koi[KOI_MAX]; /* the deepest first */
    int32_t koi_count;
    Vec4 rings[KOI_RINGS]; /* place from the origin, age in seconds, strength */
    int32_t ring_count;
    Vec4 flies[FIREFLIES_MAX]; /* place from the origin; w: glow 0..1. Only those that glow */
    int32_t fly_count;
    Vec2 light_first_m; /* south-west corner of the lit square, from the origin */
    float light[LOOK_FLY_LIGHT_COLS * LOOK_FLY_LIGHT_COLS]; /* at the height of the grass */
} LookLife;

/* her_m and origin: of the picture, metres in the world */
void look_life_collect(LookLife *life, const struct Sim *sim, Vec3 origin, float alpha);
KoiVariety koi_variety(int32_t index);
#endif
