/* view_shadows: collects what casts a shadow into a picture, the same for every view. */
#ifndef VIEW_SHADOWS_H
#define VIEW_SHADOWS_H
#include "view.h"

void view_cast_shadows(const ViewScene *scene, const ViewFrame *frame, Shadows *out);
#endif
