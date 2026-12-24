/* ears: where a sound is heard from. Her ears are where her head is, but left and right are those
 * of the screen, whichever way she faces: the player hears a thing on the side where he sees it. */
#ifndef EARS_H
#define EARS_H
#include "sound.h"
#include "vec.h"

typedef struct {
    Vec3 at;
    Vec2 right; /* unit: the way over the ground that goes to the right on the screen */
} Ears;

/* the share that each ear gets of a sound from there, its distance left out */
SoundSides ears_sides(const Ears *ears, Vec3 way);
/* above this the air takes what comes from so far away */
float ears_air_hz(float far_m);
/* Fills in what the way from `source` does to a strike whose levels hold at 1 m: it gets weaker,
 * duller and later, and has a side. */
void ears_place(const Ears *ears, Vec3 source, SoundStrike *strike);
#endif
