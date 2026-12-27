/* house: a house one can go into: its sliding door, which has a weight and runs in a groove of
 * wood, the fire in the middle of the floor, and what she does there: she slides the door open or
 * shut with her hand, and kneels down by the fire. One key does it all (ACT_INTERACT); any key to
 * walk ends it. Walls and floor are colliders of whoever builds the house; the door is one here.
 *
 * It says what she wants to do and moves the door. sim_house.c hands it her body. */
#ifndef HOUSE_H
#define HOUSE_H
#include <stdbool.h>
#include <stdint.h>

#include "colliders.h"
#include "mat4.h"
#include "vec.h"

typedef struct { /* metres in the world. The door is in the south wall and opens to the west */
    Vec3 door;    /* the middle of the shut door, on the floor in its groove */
    Vec2 door_m;  /* its breadth and height */
    float runs_m; /* so far it opens */
    Vec4 room;    /* the floor inside: west, south, east, north */
    Vec2 hearth;
    float seat_m; /* from the middle of the fire to where one sits */
} HousePlan;

typedef enum {
    HOUSE_IDLE,
    HOUSE_TO_DOOR, /* she goes to the place from which she reaches it, and turns to it */
    HOUSE_REACHES,
    HOUSE_SLIDES, /* her hand moves it */
    HOUSE_LETS_GO,
    HOUSE_TO_FIRE
} HouseAct;

typedef struct {
    bool is_there;
    HousePlan plan;
    ColliderId door;
    float door_at_m;             /* how far open the collider has it */
    float open_m, prev_open_m;   /* 0 shut .. plan.runs_m */
    bool is_near_wall;
    float door_mps;              /* above 0 it opens */
    float knock_mps;             /* it ran against its post in this step so fast, else 0 */
    HouseAct act;
    float act_s, pushed_m;       /* since the act began; and so far her hand has moved it */
    bool opens, from_inside;     /* the act */
    float hand, prev_hand;       /* 0 .. 1: how much her hand is on the door */
    Vec2 stands;                 /* where she goes to */
    float faces_rad;
    float within, prev_within;   /* 0 she is outside .. 1 inside: what the picture opens by */
    float low, prev_low;         /* 0 the south wall stands .. 1 it is down: she is close behind it */
} Dwelling;

typedef struct { /* what she is in a step */
    Vec3 at;
    float heading_rad, radius_m;
    bool wants, walks; /* the key; a key to walk, or a leap */
    bool is_free;      /* on her feet, nothing in her hands */
} HouseGuest;

void house_build(Dwelling *house, const HousePlan *plan, Colliders *colliders);
void house_set_door(Dwelling *house, float open_m, Colliders *colliders); /* there at once */
/* One step: what she wants, then the door under her hand and in its groove. True: she has come to
 * the fire and kneels down now, at `stands`, facing it. */
bool house_step(Dwelling *house, const HouseGuest *her, Colliders *colliders, float dt_s);
bool house_has_her(const Dwelling *house); /* it moves her, keys do not */
/* where the palm of her hand belongs; which hand it is */
Vec3 house_grip(const Dwelling *house);
int32_t house_hand_side(const Dwelling *house);
/* how far that hand is on its way: 0 before her .. 1 out at its side */
float house_hand_way(const Dwelling *house);
bool house_is_inside(const Dwelling *house, Vec3 at);
/* 0 all shut .. 1 wide open */
static inline float house_open_share(const Dwelling *house) {
    return house->is_there ? house->open_m / house->plan.runs_m : 1;
}
uint32_t house_hash(const Dwelling *house);
#endif
