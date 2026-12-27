/* look_folk: the meshes of the bandits for one picture, each man a part of the work that another
 * thread can do. Triangles are the same and lie in the same places as if one had built them after
 * the other. */
#ifndef LOOK_FOLK_H
#define LOOK_FOLK_H
#include "bandits.h"
#include "solid_mesh.h"

typedef struct { /* where each man ended in the mesh of the last picture: there he ends again */
    MeshEnd end[BANDIT_KINDS];
    BanditKind kind[BANDIT_KINDS];
    bool has_sword[BANDIT_KINDS][SIDE_COUNT];
    int32_t count;
    uint32_t made; /* counts up when they lie anew: triangles, letters and all */
} FolkPlaces;

typedef struct {
    SolidMesh *mesh;
    MeshMotion *motion;
    FolkPlaces *places;
    const Bandits *bandits;
    Vec3 origin;
    float alpha;
    bool fits[BANDIT_KINDS];
} FolkWork;

/* `mesh` must be empty; `motion` has room for as many vertices. Then folk_work_do for each part,
 * side by side, then folk_work_end. */
FolkWork folk_work_begin(const FolkWork *work);
int32_t folk_work_parts(const FolkWork *work); /* 0: their places are not known yet */
void folk_work_do(FolkWork *work, int32_t part);
/* one after the other, if their places were not known or were others */
void folk_work_end(FolkWork *work);
#endif
