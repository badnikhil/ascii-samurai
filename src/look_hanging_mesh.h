/* look_hanging_mesh: the triangles of one hung thing: its cloth, what holds it, and the drops that
 * fall from it when it is wet. */
#ifndef LOOK_HANGING_MESH_H
#define LOOK_HANGING_MESH_H
#include "look_hanging.h"

/* room for all of them, in LookHangings */
#define HUNG_VERTICES_MAX 9000
#define HUNG_INDICES_MAX 48000
#define HUNG_FINER_MAX 3

typedef struct {
    LookHangings *to;
    const HungCloth *hung;
    Vec3 from; /* the origin of the cloth from that of the picture */
    float alpha;
    Vec3 eye;      /* also from the origin of the picture */
    float far_m;   /* of it from the eye */
    double now_s;
    int32_t finer; /* so many parts of the mesh between two nodes, each way */
} HungMesher;

void hung_mesh_add(const HungMesher *mesher);
/* what flew off, as a letter each; origin: of the picture, in the world */
void hung_mesh_add_scraps(LookHangings *to, Vec3 origin, Vec3 eye);
#endif
