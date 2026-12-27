/* look_things: the solid things of a scene without a set, and the stones she threw, as meshes with
 * their sheets of letters; and the spheres that darken the ground under what stands on it. */
#ifndef LOOK_THINGS_H
#define LOOK_THINGS_H
#include "vec.h"

struct LookFrom;
struct LookScene;

void look_things_collect(struct LookScene *look, const struct LookFrom *from);
void look_stones_collect(struct LookScene *look, const struct LookFrom *from);
void look_add_sphere(struct LookScene *look, Vec3 at, float radius_m);
#endif
