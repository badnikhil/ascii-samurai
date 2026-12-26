/* deer_mesh: the form of a deer in the 3D view: pipes for trunk, neck, head, legs, ears, tail and
 * antlers. Each kind has one net, cut once, and the card bends its pipes: a picture needs no more
 * than the few points that each of them runs through. Its letters are laid by deer.glsl after
 * `weave`, which counts in the lengths it has at rest, so a letter stays on its place in the coat
 * however the deer moves. */
#ifndef DEER_MESH_H
#define DEER_MESH_H
#include "deer.h"
#include "mat4.h"
#include "solid_mesh.h"

/* MeshVertex.stuff, as in deer.glsl */
typedef enum {
    COAT_TRUNK,
    COAT_NECK,
    COAT_HEAD,
    COAT_LEG,
    COAT_EAR,
    COAT_TAIL,
    COAT_ANTLER
} DeerStuff;

#define DEER_PIPES 18 /* of a stag; the others have no antlers and use fewer */
#define DEER_PIPE_POINTS 5

typedef struct { /* as deer.glsl reads it: places from the picture's origin */
    Vec4 points[DEER_PIPE_POINTS]; /* w of the first: how many; of the second: 1 or -1, on which
                                      side of the ring its upper side is; of the third: by which
                                      part its middle is wider just now */
    Vec4 side;                     /* unit: its breadth; w: whose it is */
} DeerPipe;

typedef struct {
    int32_t first, count; /* of the indices */
} DeerNet;

typedef struct {
    SolidMesh mesh; /* owned; what its vertices hold: see add_net in deer_mesh.c */
    DeerNet fine[DEER_KINDS], coarse[DEER_KINDS]; /* the coarse ones have a quarter of the
                                                     triangles: for shadows */
} DeerForms;

MUST_CHECK bool deer_forms_init(DeerForms *forms);
void deer_forms_shutdown(DeerForms *forms);
/* `self`: which of the herd */
void deer_pipes(const Deer *deer, int32_t self, Vec3 origin, float alpha,
                DeerPipe out[DEER_PIPES]);
/* 0..1: how much of its red summer coat with the white spots it wears, by the calendar */
float deer_summer_coat(const SimClock *clock);
#endif
