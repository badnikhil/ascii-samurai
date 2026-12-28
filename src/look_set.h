/* look_set: the things of a place that only the 3D picture knows: a house, a tree, lamps, a pond.
 * A scene builds its set once; the sim knows no more of it than the colliders that the scene adds.
 */
#ifndef LOOK_SET_H
#define LOOK_SET_H
#include <math.h>
#include <stdbool.h>

#include "hanging.h"
#include "mat4.h"
#include "solid_mesh.h"

#define LOOK_SET_HANGINGS 8
#define LOOK_LAMPS 96 /* those near her shine: look_lamps.h */

/* what things are made of: the numbers after hero_mesh's, as in things.glsl */
typedef enum {
    THING_PROP = 15,
    THING_STONE,
    THING_TILE,
    THING_RIDGE,
    THING_PLANK,
    THING_POST,
    THING_PAPER, /* a sliding door of paper with light behind it */
    THING_LAMP,  /* a paper lantern */
    THING_FIRE,
    THING_FLAG,
    THING_BARK,
    THING_NEEDLE,
    THING_ROCK,
    /* what set_build.h covers things with: a letter brings its own sign and brightness */
    SET_FIRST = 40,
    SET_SHOJI = SET_FIRST, /* paper of a door, light behind it by night */
    SET_LANTERN,           /* paper of a lantern, the same */
    SET_FLAME,
    SET_WOOD, /* pale, planed */
    SET_BEAM, /* dark, old */
    SET_PLASTER,
    SET_TILE,
    SET_TATAMI,
    SET_STRAW,
    SET_STONE,
    SET_RED,
    SET_INDIGO,
    SET_LEAF,
    SET_MOSS,
    SET_BAMBOO,
    SET_BLOSSOM,
    SET_IRIS,
    SET_WARM_STONE,
    SET_WATER, /* that falls */
    SET_END
} ThingStuff;

typedef enum {
    LAMP_PLAIN,   /* shines as long as it is dark, and nothing stops its light */
    LAMP_ON_POST, /* the same, but she throws a shadow in it */
    LAMP_FLAME,   /* stands; what is round it throws shadows */
    LAMP_IN_ROOM, /* the same, and its halo ends at the walls */
    LAMP_HANGS,   /* a flame that swings in the wind */
    LAMP_FIRE,    /* in the open: it moves, and burns by day too */
    LAMP_HEARTH,  /* the same in a room */
    LAMP_SLIDES,  /* no lamp: a door that slides, with what is on it */
    LAMP_IN_HOUSE, /* in a room of the village: its walls and doors throw shadows */
    LAMP_DOOR     /* a lamp in the room behind a paper door: light falls through the lattice */
} LampKind;

/* what a lamp is, beside its place in LookSet.lamps; look_lamps.h fills it in */
typedef struct {
    uint8_t kind, house; /* LampKind; the lamps of one house are lit and go out together */
    Vec3 moved_m;        /* LAMP_ON_POST: so far it has fallen from its place */
    float cord_m;        /* LAMP_HANGS: from its flame up to its hook */
    Vec3 left_up, right_up, left_low; /* LAMP_DOOR: the paper, seen from outside, from `at` */
    Vec2 squares;                     /* LAMP_DOOR: of the lattice, across and down */
} LookLamp;

typedef struct LookSet {
    SolidMesh mesh; /* metres from `at` */
    Vec3 at;
    Vec4 lamps[LOOK_LAMPS]; /* also from `at`; w: how strong, 1 lights a yard */
    LookLamp lamp[LOOK_LAMPS];
    int32_t lamp_count;
    Hanging hanging[LOOK_SET_HANGINGS]; /* cloth in the wind, also from `at` */
    int32_t hanging_count;
    bool is_in_the_wild; /* it stands on the island, whose ground and water go on round it */
    Vec4 pond;           /* its middle from `at` and half its size; 0: none */
} LookSet;

#define LOOK_YAW_RAD \
    (PI_F / 3) /* letters that stand upright in the picture do so for this camera */
#define LOOK_DOWN_RAD 0.84f

/* the camera never turns, and leans little: the way to it, and to the right in its picture */
static inline Vec3 look_to_eye(void) {
    return (Vec3){ -cosf(LOOK_YAW_RAD) * cosf(LOOK_DOWN_RAD),
                   -sinf(LOOK_YAW_RAD) * cosf(LOOK_DOWN_RAD), sinf(LOOK_DOWN_RAD) };
}
static inline Vec3 look_picture_right(void) {
    return (Vec3){ sinf(LOOK_YAW_RAD), -cosf(LOOK_YAW_RAD), 0 };
}
#endif
