/* look_wood: the pieces of wood.h in the picture: the same faces with the same letters that the
 * thing had when it was whole, where they are now. */
#ifndef LOOK_WOOD_H
#define LOOK_WOOD_H
#include "village_look.h"
#include "wood.h"

struct LookScene;

/* after village_look_collect; alpha: between the last two steps */
void look_wood_collect(VillageLook *look, const Wood *wood, float alpha);
/* letters, with those of look_blow: the cut as it grows, and what a landing throws up */
void look_wood_add_blow(struct LookScene *look, const Wood *wood, const Trees *trees, float alpha);

/* where a piece is between two steps, from Wood.origin */
typedef struct {
    Vec3 at, foot, tilts; /* turned by tilts about its foot */
    BodyAxes axes;
} WoodPose;
WoodPose look_wood_pose(const WoodPiece *piece, float alpha);
Vec3 look_wood_posed(const WoodPose *pose, Vec3 on_piece);
#endif
