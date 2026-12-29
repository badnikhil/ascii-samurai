/* archery_view: the camera while she shoots: behind her, low, looking along the arrow, so that what
 * she aims at is in the picture; when the arrow has struck it goes back to where it was. */
#ifndef ARCHERY_VIEW_H
#define ARCHERY_VIEW_H
#include "scene.h"

bool archery_view_step(Scene *s); /* true: the picture is its own */
#endif
