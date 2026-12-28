/* horse_mesh: the form of the horse in the 3D view, as bent pipes (pipes.h): trunk, neck, head, legs
 * and ears, its mane and tail lock by lock, and its saddle, stirrups and reins. */
#ifndef HORSE_MESH_H
#define HORSE_MESH_H
#include "horse.h"
#include "pipes.h"

/* MeshVertex.stuff, as in deer.glsl under HORSE */
typedef enum {
    HORSE_COAT_TRUNK,
    HORSE_COAT_NECK,
    HORSE_COAT_HEAD,
    HORSE_COAT_LEG,
    HORSE_COAT_EAR,
    HORSE_COAT_SHOULDER,
    HORSE_HAIR,
    HORSE_BLANKET,
    HORSE_LACQUER, /* the wood of the saddle, the stirrups */
    HORSE_ROPE     /* reins and straps */
} HorseStuff;

#define HORSE_STRANDS 22 /* of the tail */
#define HORSE_PIPES (28 + HORSE_STRANDS + HORSE_LOCKS)

MUST_CHECK bool horse_form_init(SolidMesh *mesh); /* the net of all pipes, as at rest */
void horse_pipes(const Horse *horse, Vec3 origin, float alpha, PipeWay out[HORSE_PIPES]);
#endif
