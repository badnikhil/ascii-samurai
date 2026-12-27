/* village_posts: where the lanterns on posts stand along the ways of a village, for who lights them
 * in the evening. */
#ifndef VILLAGE_POSTS_H
#define VILLAGE_POSTS_H
#include "village.h"

/* after everything solid is there; the posts become solid too */
void village_posts_place(Village *village, MappedLand land, Colliders *colliders);
/* one more, solid; nothing when there are VILLAGE_POSTS_MAX */
void village_post_stand(Village *village, LanternPost post, const Terrain *terrain,
                        Colliders *colliders);
/* where its lantern hangs, the very place that the picture gives its lamp */
Vec2 village_post_lamp_m(const LanternPost *post);
#endif
