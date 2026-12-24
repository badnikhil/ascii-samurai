/* village_look: the village as the 3D picture draws it: every post, board, bundle of thatch and
 * leaf as a flat face, on which the card writes the letters (village.glsl); the light in the
 * windows; and where smoke comes out of the roofs. Built once for a village, plain data. */
#ifndef VILLAGE_LOOK_H
#define VILLAGE_LOOK_H
#include <stdbool.h>
#include <stdint.h>

#include "mat4.h"
#include "must_check.h"
#include "village.h"

#define VILLAGE_FACES_MAX 40000
#define VILLAGE_LAMPS_MAX 96
#define VILLAGE_SMOKES_MAX VILLAGE_HOUSES_MAX

typedef enum {            /* what a face is made of: the same numbers as in village.glsl */
               FACE_DARK, /* under a floor, in a well: nothing to see, and nothing behind it either
                           */
               FACE_WOOD, /* posts and beams, one letter after the other along them */
               FACE_BOARDS,
               FACE_THATCH,
               FACE_THATCH_END, /* cut straws at the eaves */
               FACE_BUNDLE,     /* the ridge: bark and bound straw */
               FACE_PLASTER,
               FACE_PAPER,
               FACE_DOOR,
               FACE_TILE,
               FACE_STONE,
               FACE_SOIL,
               FACE_LEAF, /* leaves, fish and folded paper are only the letter, no body under it */
               FACE_FISH,
               FACE_ROPE,
               FACE_RED,  /* the painted wood of a torii */
               FACE_CANE, /* of fences and racks */
               FACE_WHITE,
               FACE_LOGS /* firewood, seen from its ends */
} FaceStuff;

typedef struct {         /* as the shader reads it */
    Vec3 corner[4];      /* above left and right, below left and right from outside; from `at` */
    uint16_t cols, rows; /* of letters at the usual distance of the camera */
    uint8_t stuff, glow; /* a FaceStuff; paper: how much light is behind it */
    uint8_t spare[2];
    uint32_t seed;
} VillageFace;

typedef struct {
    VillageFace *faces; /* owned */
    int32_t face_count, left_out;
    Vec3 at;                       /* the middle of the village, metres in the world */
    Vec4 lamps[VILLAGE_LAMPS_MAX]; /* from `at`; w: how strong */
    int32_t lamp_count;
    Vec4 smokes[VILLAGE_SMOKES_MAX]; /* where it leaves a roof, from `at`; w: a number of its own */
    int32_t smoke_count;
    uint32_t made; /* how many villages so far: a new number when the card has to load it again */
    const Village *made_from; /* only to know it again */
    Vec2 middle_m;
} VillageLook;

/* does nothing when it knows this village; without memory (with a message) nothing is drawn */
void village_look_collect(VillageLook *look, const Village *village, const Terrain *terrain);
void village_look_free(VillageLook *look); /* safe on a zeroed one */
/* the lamps nearest to a point, metres in the world, fading out before they are left out; returns
 * how many it wrote, at most `max` */
int32_t village_look_lamps(const VillageLook *look, Vec3 near_m, Vec4 *out_world, int32_t max);
#endif
