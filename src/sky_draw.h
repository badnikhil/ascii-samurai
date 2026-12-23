/* sky_draw: the sky of the side view behind the stars: the colours of the air, the sun and the
 * moon.
 *
 * The view looks north, but the sun and the moon cross the sky in the south, behind it. So the
 * southern half of the sky is folded over onto the northern one, east stays right and west left:
 * both rise on the right, climb as high as they do in the world and set on the left. They, and the
 * colours round them, are also drawn a little closer to the middle of the horizon than the stars,
 * so that a sun due east or high above in June still stands on the screen as a whole. */
#ifndef SKY_DRAW_H
#define SKY_DRAW_H
#include "sky_light.h"
#include "sky_view.h"
#include "view.h"

void sky_draw_side(const SkyLight *light, const ViewFrame *frame, ViewOut *out);
/* where the middle of the sun or the moon is shown */
ScreenPos sky_body_at(SkyFrame sky, Vec3 toward);
#endif
