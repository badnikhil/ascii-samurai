/* look_grass_fire: a fire in the grass (grass_fire.h) as the 3D picture needs it: the places its
 * flames, embers and smoke come from, which the card makes them of (glr_fire.h), and a few lamps for
 * all of its light. The black ground it leaves is in look_wet.h. */
#ifndef LOOK_GRASS_FIRE_H
#define LOOK_GRASS_FIRE_H
#include <stdint.h>

#include "grass_fire.h"
#include "mat4.h"

struct LookScene;
struct Sim;

/* A burning cell has a spot for as long as it burns: what flies from it knows it by that number.
 * When more cells burn than there are spots some of them stay without flames. */
#define GRASS_SPOTS 256
#define GRASS_FIRE_LAMPS 6

/* so many places the card has for each kind, after those of LookFires */
#define GRASS_SMOKE 32768
#define GRASS_FLAME 24576
#define GRASS_EMBER 4096

typedef struct {
    GroundCell cell;
    int32_t rests_steps; /* since it went out: its last flames still rise */
    bool is_used;
} GrassSpot;

typedef struct {
    Vec2 at_m; /* on the ground, in the world */
    float strong;
    float flames_m; /* how high the tallest are that it stands for */
} GrassFireLamp;

typedef struct {
    GrassSpot spot[GRASS_SPOTS];
    uint16_t spot_of[GRASS_FIRE_CELLS]; /* 1 + the spot of a cell, by grass_fire_index; 0: none */
    int32_t spot_count;                 /* all that are used come before this one */
    /* for the card: the place from the origin, w: how long its flames are when it burns best, or,
     * when it has none left, below 0: how hot its embers are, 0 .. -1; and how much it burns, 0..1 */
    Vec4 spot_at[GRASS_SPOTS];
    float spot_burns[GRASS_SPOTS];
    float steams;
    GrassFireLamp lamp[GRASS_FIRE_LAMPS];
    bool is_lit;
} LookGrassFire;

/* Its lamps go into the set from number `lamps` on: returns how many the set has then. After
 * look_fires_collect. */
int32_t look_grass_fire_collect(struct LookScene *look, const struct Sim *sim, int32_t lamps);
#endif
