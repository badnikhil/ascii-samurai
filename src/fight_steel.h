/* fight_steel: swords as solid things for one small part of a step. Each has a mass and a speed;
 * blades stop each other, slide along each other and are thrown off, and they stop at hats and
 * bodies. The hands of whoever holds one keep it within the reach of his arms.
 *
 * What nears the other within the part is stopped before it is there, so the fastest blade does not
 * jump over the thinnest. */
#ifndef FIGHT_STEEL_H
#define FIGHT_STEEL_H
#include <stdbool.h>
#include <stdint.h>

#include "fight_shapes.h"

typedef enum {
    MEETS_STEEL,  /* blade on blade */
    MEETS_BODY,   /* a blade in cloth and body */
    MEETS_WOOD,   /* a hat, a sheath */
    MEETS_GROUND, /* a blade on the ground */
    MEETS_FINGERS /* skin on steel: no ring */
} FightMeets;

#define STEEL_BLADES_MAX 8

typedef struct { /* for sound, sparks, dust, and minds */
    FightMeets with;
    int32_t who, whom; /* whose blade; whose blade or body it met */
    Vec3 at, normal;   /* from whom to who */
    float impulse_ns;  /* how hard */
    float slide_mps;   /* along each other */
    bool is_new;       /* else they were touching a step ago: it slides */
    float along[2];    /* on who's blade and on whom's, metres from the guard */
    BodySolid part;    /* of MEETS_BODY */
} FightEvent;

typedef struct {
    KatanaPose pose;
    Vec3 vel_mps, spin_radps;
    float kg, turn_kgm2, roll_kgm2; /* of sword and hands: across the blade, about it */
    float long_m;
    bool is_held;
    bool is_loose; /* no hand has it: it lies, sticks or flies, and meets nothing */
    bool is_hers;  /* no force moves it: what is in its way gives way */
    Vec3 shoulder[SIDE_COUNT], shoulder_mps[SIDE_COUNT];
    float grip_m[SIDE_COUNT]; /* of the fists behind the guard; below 0: not on the hilt */
    float arm_most_m, arm_least_m;
    BodyShape body;
    float ground_m;
    /* out: what his body gets of it, newton seconds */
    Vec3 push_ns;
    float push_height_m, turn_ns_m; /* where on average; about the upright */
} SteelFighter;

/* moves the swords by dt_s; adds to events what met */
int32_t fight_steel_part(SteelFighter all[], int32_t count, FightEvent events[],
                         int32_t event_count, int32_t events_max, float dt_s);
/* how deep the deepest blade is in anything, metres; which: 0 blade, 1 body, 2 hat */
float fight_steel_depth(const SteelFighter all[], int32_t count, int32_t *who, int32_t *whom);
/* does one of these two blades lie on the other side of the other than a moment ago? */
bool fight_steel_jumped(const SteelFighter was[], const SteelFighter now[], int32_t a, int32_t b);
/* the one of the same pair and kind among them, or `count` */
int32_t fight_event_same(const FightEvent events[], int32_t count, const FightEvent *event);
/* his own hands hold his blade: those parts of him it can meet */
static inline bool is_own_solid(int32_t part) {
    return part < SOLID_ARM || part >= SOLID_THIGH;
}
#endif
