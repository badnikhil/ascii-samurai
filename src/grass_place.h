/* grass_place: a place in the grass where people have been for long. */
#ifndef GRASS_PLACE_H
#define GRASS_PLACE_H
#include "grass.h"

/* Bare earth in the middle, short grass round it, some 15 m across; it frays out. */
void grass_tread_place(Grass *grass, Vec2 middle);
#endif
