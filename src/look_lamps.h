/* look_lamps: lanterns and lit doors as lights of the 3D picture: which of them burn at this hour,
 * how each flame flickers, how a lantern swings in the wind, and which few light the picture. The
 * sim knows nothing of it. glr_lamps.c works out their shadows, lamps.glsl their light. */
#ifndef LOOK_LAMPS_H
#define LOOK_LAMPS_H
#include "atmosphere.h"
#include "lamp_orders.h"
#include "lantern_swing.h"
#include "look_set.h"
#include "shock.h"
#include "sky_light.h"
#include "wind.h"

#define LAMPS_SHINING 16    /* the lamps nearest to her light a picture, */
#define LAMPS_WITH_SHADOW 8 /* and the first of them throw shadows */
#define LAMPS_WITH_HALO 4   /* so many light the air round them in the light picture */
#define LAMP_REACH_M 9.0f   /* no light farther from a lamp than this, */
#define LAMP_REACHES_ON 5.0f    /* unless it is stronger than so much, as a house on fire is: */
#define LAMP_FARTHEST_M 27.0f /* then up to here */

/* ---- for who builds a LookSet: what the lamp is that was put into the table last ---- */

typedef struct { /* how much a set held at some moment */
    int32_t vertices, letters;
} LampMark;
LampMark look_lamps_mark(const LookSet *set);
/* What was added since the mark is this lamp's: it swings with it, and its paper is dark when the
 * lamp is out. The lamps of a house share its number. */
void look_lamps_own(LookSet *set, LampMark since, uint8_t house);
void look_lamps_is_flame(LookSet *set);
void look_lamps_is_in_room(LookSet *set); /* a flame with walls round it */
void look_lamps_is_hearth(LookSet *set);
/* what was added since the mark is the door that LampMoment.door_open_m moves to the west */
void look_lamps_slides(LookSet *set, LampMark since);
void look_lamps_hangs(LookSet *set, float cord_m);
typedef struct {
    Vec3 left_up, right_up, left_low; /* its paper, seen from outside */
    Vec2 squares;
} LampDoor;
void look_lamps_behind(LookSet *set, const LampDoor *door);

/* ---- one display frame ---- */

typedef struct {
    int32_t lamp;      /* its number in the set; -1: nothing here */
    Vec3 at, rest;     /* the light now, and when nothing moves it; from LampMoment.origin */
    float now, steady; /* how strong; steady: without flicker, by which signs are chosen */
    float shadow;      /* 0..1: how much its shadows count */
    float halo;      /* 0..1: the same of its light in the air, in the light picture; 0 of a door */
    Vec3 inside;     /* LAMP_DOOR: the flame in the room */
    Vec4 to_door[3]; /* a place, from the origin, as (across, up, ahead) seen from that flame: */
    float door_near_m; /* the paper is -ahead .. ahead both ways and so far ahead; 0: no door */
    Vec2 squares;
    bool is_in_room; /* walls stop its light in the air too */
    bool is_fire;    /* an open one, in a room or not */
    bool is_in_house; /* LAMP_IN_HOUSE */
    bool is_hearth;  /* and what stands before it is a shadow on the paper of the doors */
} LampLight;

typedef struct {
    Vec4 state[LOOK_LAMPS];          /* tilt east and north, height of the hook, 0 out .. 1 lit, above 1: it flares */
    LampLight lights[LAMPS_SHINING]; /* a lamp keeps its place here as long as it is near */
    float haze;                      /* look_lamp_haze */
    /* of those that hang: before and after the last step of the simulation that they have seen */
    LanternSwing swing_before[LOOK_LAMPS], swing[LOOK_LAMPS];
    int32_t swung_steps, swinging; /* the number of that step; how many lamps they are of */
    float door_open_m;               /* of LampMoment */
} LookLamps;

typedef struct {
    const SkyLight *sky;
    const WindField *wind;
    const Shock *shock;       /* or NULL */
    const LampOrders *orders; /* or NULL: every lamp keeps its hours */
    double now_s;             /* of the moment, on the clock of the orders */
    double calendar_day; /* clock_calendar_day */
    float time_s; /* of play; the lanterns swing on by the steps since the last time */
    uint32_t seed;       /* of RNG_STREAM_LAMPS */
    float dusk;          /* LookLight.lamps */
    Vec3 origin, her;    /* metres in the world */
    float door_open_m;   /* so far the sliding door of the set is open */
    float within;        /* 0 she is outside the house .. 1 inside */
} LampMoment;
void look_lamps_collect(LookLamps *lamps, const LookSet *set, const LampMoment *moment);

/* 0..1: does the lamp burn? It is lit when the sun is low, and blown out late in the evening. */
float look_lamp_lit(double calendar_day, float sun_z, uint8_t house, int32_t lamp, uint32_t seed);
/* 0..1: how much of their light falls about `at`, metres from LampMoment.origin; no shadows */
float look_lamps_on(const LookLamps *lamps, Vec3 at);
/* how far its light goes; lamps.glsl has the same */
static inline float look_lamp_reach_m(float steady) {
    return clampf(LAMP_REACH_M * steady / LAMP_REACHES_ON, LAMP_REACH_M, LAMP_FARTHEST_M);
}
/* 0..1: how much of their light hangs in the air: damp air shows it, dry air does not */
float look_lamp_haze(float relative_humidity);
/* 0..1: mist hangs in calm air near its dew point; the sun on the ground dries it from below */
float look_mist_in(const Atmosphere *air, float sun_z);
/* about 1: soft, with a rare dip */
float look_lamp_flicker(float time_s, uint32_t seed);
#endif
