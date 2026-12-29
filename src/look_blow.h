/* look_blow: her blow as the 3D picture shows it: the arc of letters that a fast blade leaves in
 * the air, and a bright line of letters on each thing where the blade met it. A letter has its
 * place in the air for good: the arc does not follow the blade, it goes out behind it. */
#ifndef LOOK_BLOW_H
#define LOOK_BLOW_H
#include <stdbool.h>
#include <stdint.h>

#include "blow.h"

#define BLOW_LETTERS 12000
#define BLOW_NEAR 4096

struct LookScene;
struct Sim;

#define BLOW_TRACE 17
typedef struct { /* a mark as it lies on what is seen: a solid thing is simpler than its picture */
    uint32_t seed; /* the mark's; it is worked out once */
    int32_t count; /* 0: along the solid thing itself, or: */
    bool is_bare;  /* no face near: no mark */
    Vec3 at[BLOW_TRACE];
} BlowTrace;

typedef struct {        /* as blow.glsl reads it */
    Vec3 pos;           /* its middle, from the picture's origin */
    Vec3 along, over;   /* half its breadth and height */
    float light, white; /* 0..1: how much of it is left; 0 the colour of the arc, 1 white, or: */
    float glyph;        /* code - 32, or BLOW_HALO */
} BlowLetter;
#define BLOW_SPARK 2.0f    /* in place of `white` */
#define BLOW_SPLINTER 3.0f /* the same */
#define BLOW_DUST 4.0f     /* the same */
#define BLOW_DROP 5.0f     /* the same: water */
#define BLOW_STEAM 5.2f    /* the same: water that a large fire lights has 5.4 */
#define BLOW_LIT_DROP 5.4f
#define BLOW_IMAGE 6.0f    /* the same: she in light, where she was a moment ago; up to 1 more: at her outline */
#define BLOW_BOLT 8.0f     /* the same: lightning (look_storm.h) */
#define BLOW_BOLT_GLOW 9.0f
#define BLOW_SCAR 10.0f    /* the same: wood that glows, and is pale when it has cooled */
#define BLOW_PRINT 11.0f   /* the same: pressed into the ground, darker than it */
#define BLOW_FRESH 12.0f   /* the same: wood that is being cut */
#define BLOW_SOIL 13.0f    /* the same: earth and chips, in the light of the hour */
#define BLOW_CRUMB 14.0f   /* the same: dark earth, up to 0.9 more: torn grass, in the light of the hour */
#define BLOW_HALO -1.0f    /* no sign: a soft light */
#define BLOW_BODY -2.0f    /* no sign: the whole cell, dark light behind the letters of an image */

typedef struct {
    BlowLetter letters[BLOW_LETTERS];
    int32_t letter_count;
    BlowTrace traces[BLOW_MARKS];
    int32_t near[BLOW_NEAR], near_count; /* the first corner of each face round the last mark */
    float dim;                           /* blow_dim, or 0 when that is switched off */
} LookBlow;

/* what of it is in the picture that look_scene_collect has just collected */
void look_blow_collect(struct LookScene *look, const Blow *blow, const struct Sim *sim, bool dims);
#endif
