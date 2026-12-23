/* sword_room: whether a move of hers has room among the solid things round her, asked before she
 * makes it. Nothing here moves the sword. */
#ifndef SWORD_ROOM_H
#define SWORD_ROOM_H
#include <stdbool.h>

#include "colliders.h"
#include "hero_sword.h"
#include "skeleton.h"

/* where the blow of this cut begins, with her where she stands now: the blade and her arms are in
 * nothing */
bool sword_has_room(const HeroSword *sword, const Skeleton *body, const Colliders *colliders,
                    SwordMoveId id);
/* so much more room does the hilt need before her to draw, m; 0 when there is enough */
float sword_draw_lacks_m(const Skeleton *body, const Colliders *colliders);
/* so far must the point be raised on guard for the blade to be free, rad; 0 when it is, a right
 * angle when nothing helps */
float sword_guard_raise(const HeroSword *sword, const Skeleton *body, const Colliders *colliders);
#endif
