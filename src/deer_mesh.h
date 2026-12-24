/* deer_mesh: the form of a deer in the 3D view, from its joints: pipes for trunk, neck, head, legs,
 * ears, tail and antlers. Its letters are laid by deer.glsl after `weave`, which counts in the
 * lengths it has at rest, so a letter stays on its place in the coat however the deer moves. */
#ifndef DEER_MESH_H
#define DEER_MESH_H
#include "deer.h"
#include "solid_mesh.h"

/* MeshVertex.stuff, as in deer.glsl. MeshVertex.place: x 0 on the under side .. 1 on the upper
 * one (of a leg: its back .. its front), y 0 .. 1 along the pipe. */
typedef enum {
    COAT_TRUNK,
    COAT_NECK,
    COAT_HEAD,
    COAT_LEG,
    COAT_EAR,
    COAT_TAIL,
    COAT_ANTLER
} DeerStuff;

#define DEER_MESH_VERTICES (DEER_MAX * 2400)
#define DEER_MESH_INDICES (6 * DEER_MESH_VERTICES)

/* places are counted from origin */
void deer_mesh_add(SolidMesh *mesh, const Deer *deer, Vec3 origin, float alpha);
/* 0..1: how much of its red summer coat with the white spots it wears, by the calendar */
float deer_summer_coat(const SimClock *clock);
#endif
