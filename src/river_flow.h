/* river_flow: which way the water of the rivers and brooks runs, and how fast, from the fall of
 * their beds. For the picture and for whoever is in the water. */
#ifndef RIVER_FLOW_H
#define RIVER_FLOW_H
#include "terrain.h"

/* m/s at a post in the middle of a stream */
Vec2 river_flow_from(const Terrain *t, int32_t post);
/* The same round any point: the streams within reach carry it along, the nearest most; 0 without
 * one. */
Vec2 river_flow_near(const Terrain *t, Vec2 at_m);
#endif
