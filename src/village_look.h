/* village_look: the village as the 3D picture draws it: every post, board, bundle of thatch and
 * leaf as a flat face, on which the card writes the letters (village.glsl); the light in the
 * windows; and where smoke comes out of the roofs. Built once for a village, plain data. */
#ifndef VILLAGE_LOOK_H
#define VILLAGE_LOOK_H
#include <stdbool.h>
#include <stdint.h>

#include "look_set.h"
#include "mat4.h"
#include "must_check.h"
#include "screens.h"
#include "village.h"

#define VILLAGE_FACES_MAX 40000
#define VILLAGE_LAMPS_MAX LOOK_LAMPS
#define VILLAGE_SMOKES_MAX VILLAGE_HOUSES_MAX

/* what a face is made of: the same numbers as in village.glsl */
typedef enum {
    FACE_DARK, /* under a floor, in a well: nothing to see, and nothing behind it */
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
    FACE_LEAF, /* leaves and folded paper are only the letter, no body under it */
    FACE_FISH,
    FACE_RED,  /* the painted wood of a torii */
    FACE_CANE, /* of fences and racks */
    FACE_WHITE,
    FACE_LOGS, /* firewood, seen from its ends */
    FACE_STEP, /* a round flat stone to walk on, cut out of its face */
    FACE_LANTERN, /* paper on ribs, with a crest, light behind it as in FACE_PAPER */
    FACE_FRESH,   /* where a blade went through wood */
    FACE_TORN,    /* FACE_LANTERN with a hole along its lower edge */
    FACE_RINGS,   /* paper with the rings of a target */
    FACE_CLAY,    /* glow: how high on the jar, its shoulder is glazed; above a half: raw, inside */
    FACE_GRAIN,   /* rice */
    FACE_SHOJI,   /* FACE_PAPER that was cut or pierced (look_screens.h): VillageFace.solid is 1 +
                     its place there in the picture; */
    FACE_SHOJI_BACK, /* the same from inside, its rows from below to above */
    FACE_FLAP,    /* a strip of it that hangs loose */
    FACE_ROPE,    /* laid rope: its strands, one letter after the other along it */
    FACE_BRONZE   /* of a bell; glow: 0 its bare wall, then a band, a boss, the lotus it is struck on */
} FaceStuff;

typedef struct {         /* as the shader reads it */
    Vec3 corner[4];      /* above left and right, below left and right from outside; from `at` */
    uint16_t cols, rows; /* of letters at the usual distance of the camera */
    uint8_t stuff, glow; /* a FaceStuff; paper: how much light is behind it; boards: above 0 they
                            lay flat as they were built, and keep those letters when they fall */
    uint8_t lamp; /* 1 + the lamp behind the paper, which goes dark with it; 0: none */
    uint8_t solid; /* the faces of one board or beam have one number; 0: a mere sheet, or
                      SOLID_CORD; in the picture of FACE_TORN: how far it is open */
    uint32_t seed;
} VillageFace;

#define SOLID_CORD UINT8_MAX /* it tears when what it hangs on is cut */

typedef struct { /* what a blade has left of a face; its letters stay where they were */
    VillageFace face;
    Vec2 part[4]; /* corners in the order of the face's, 0..1 across and down it */
    Vec2 charred; /* for the picture: how black it is from fire, 0..1, and up to which height */
    uint8_t burnt[4]; /* of a house on fire, at those corners: 0 whole .. 255 burnt away */
} FacePart;
#define VILLAGE_HOUSE_PARTS_MAX 16384
#define VILLAGE_PARTS_MAX (VILLAGE_HOUSE_PARTS_MAX + 4096)

typedef struct { /* look_screens.h; the first three as screens.glsl reads them */
    Vec4 door[SCREENS_MAX];
    Vec4 line[SCREENS_MAX * SCREEN_TEARS], tear[SCREENS_MAX * SCREEN_TEARS];
    int32_t count;
    int32_t hidden; /* so many of them are taken out of VillageLook.faces */
    uint32_t seed[SCREENS_MAX]; /* of the letters on the paper as it was, */
    uint8_t glow[SCREENS_MAX];  /* and how much light was behind it */
    Vec3 slid_m[SCREENS_MAX]; /* a villager has pushed it so far aside */
    bool is_moving; /* what light gets through changes from picture to picture */
} LookScreens;

typedef struct {
    VillageFace *faces; /* owned */
    int32_t face_count, left_out;
    int32_t room; /* for so many */
    int32_t cut_count; /* the last of the faces: only a letter or a round stone, with holes */
    Vec3 at;           /* the middle of the village, metres in the world */
    Vec4 lamps[VILLAGE_LAMPS_MAX]; /* from `at`; w: how strong */
    int32_t lamp_count;
    bool is_on_post[VILLAGE_LAMPS_MAX];    /* a lantern in the open; false: behind a window */
    Vec3 lamps_moved_m[VILLAGE_LAMPS_MAX]; /* so far it has fallen with a post that was cut */
    Vec4 smokes[VILLAGE_SMOKES_MAX]; /* where it leaves a roof, from `at`; w: a number of its own */
    int32_t smoke_count;
    int32_t prop_faces[VILLAGE_PROPS_MAX + 1]; /* prop i: from [i] up to [i + 1] */
    bool props_gone[VILLAGE_PROPS_MAX];        /* they are drawn as parts */
    /* house i: from [i] up to [i + 1] */
    int32_t house_faces[VILLAGE_BUILDINGS_MAX + 1];
    VillageFace *of_houses; /* owned: a copy of these faces, for those that burn are taken out, */
    bool houses_gone[VILLAGE_BUILDINGS_MAX]; /* and drawn as parts */
    FacePart *parts;                           /* owned: of what is cut, where it is now */
    int32_t part_count;
    int32_t house_part_count; /* the first so many of them are houses on fire, */
    uint32_t houses_made;     /* a new number each time that these are made anew */
    struct { /* what they were made of */
        uint32_t tick, changes, steps_seen;
    } houses_of;
    int32_t straw_gone; /* so much of all roofs is burnt away, in steps: the sky sees the ground */
    LookScreens screens;
    uint32_t made;    /* how many villages so far */
    uint32_t changes; /* of the faces: a new number when the card has to load them again */
    const Village *made_from; /* only to know it again */
    Vec2 middle_m;
} VillageLook;

/* does nothing when it knows this village; without memory (with a message) nothing is drawn */
void village_look_collect(VillageLook *look, const Village *village, const Terrain *terrain);
/* room for what is cut, which may be a tree where no village is; false: no memory */
MUST_CHECK bool village_look_make_parts(VillageLook *look);
/* takes the faces of those props out, or of a house, and the smoke over its roof */
void village_look_hide_props(VillageLook *look, const bool gone[VILLAGE_PROPS_MAX]);
/* and a paper door, its low board too, from inside and outside: the sheet that was outside */
VillageFace village_look_hide_door(VillageLook *look, const Screen *door);
void village_look_hide_house(VillageLook *look, int32_t house, const Plot *walls);
void village_look_free(VillageLook *look); /* safe on a zeroed one */
#endif
