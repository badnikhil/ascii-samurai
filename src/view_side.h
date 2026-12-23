/* view_side: the orthographic side projection, looking north (x east -> right,
 * z up -> up, y = depth). */
#ifndef VIEW_SIDE_H
#define VIEW_SIDE_H
#include "view.h"

#define HORIZON_FRACTION 0.72f /* how far down the screen the camera's ground height sits */
#define SLAB_NEAR_M 3.0f       /* the slab that is drawn: from this far in front of the focus ... */
#define SLAB_FAR_M 30.0f       /* ... to this far behind it */
#define SLAB_FADE_M 20.0f      /* something this far from the focus is at half brightness */

void view_side_frame(ViewFrame *frame, Vec3 look_at);
void view_side_draw(const ViewScene *scene, const ViewFrame *frame, ViewOut *out);
#endif
