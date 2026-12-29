/* look_archery: her bow, its string, her quiver and all arrows in the 3D picture, made of
 * characters that lie along them: | on the limbs and the string, - on a shaft, > at its tip, = for
 * its feathers. The flame of an arrow that burns is one of look_flames.h. */
#ifndef LOOK_ARCHERY_H
#define LOOK_ARCHERY_H
#include <stdint.h>

struct LookScene;
struct LookFrom;
struct Sim;

/* into the solid things of the picture, before they are drawn; and its sparks on stone */
void look_archery_collect(struct LookScene *look, const struct LookFrom *from);
/* A burning tip is a lamp, numbered from `lamps` on: returns how many there are then. */
int32_t look_archery_lamps(struct LookScene *look, const struct Sim *sim, int32_t lamps,
                           float alpha);
#endif
