/* hero_distance: with the sword in her hands she keeps what stands ahead as far off as a cut needs.
 * One rule, asked in every step from where she will be: keys do not lead her nearer, she brakes in
 * time, steps back when she is too near already, and a blow does not begin before her hands have
 * room for it. */
#ifndef HERO_DISTANCE_H
#define HERO_DISTANCE_H
#include "hero.h"
#include "hero_sword.h"
#include "input.h"
#include "world.h"

typedef struct {
    Hero *legs;
    HeroSword *sword;
    const Entity *body;
} Swordswoman;

/* After hero_sword_step and before hero_step_control, which gets the keys that this returns: those
 * of `in`, without one that leads her into what she is about to cut. */
Input hero_keep_distance(const Swordswoman *she, const EntitySurroundings *around, const Input *in);
#endif
