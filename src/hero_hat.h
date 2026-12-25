/* hero_hat: a kasa, the wide shallow hat of plaited bamboo that wanderers wear low over their eyes.
 * It sits on her head as a rigid form of its own, throws its shade on what is under it (hat_leaves
 * in common.glsl), and trembles when a blow goes past it. Seen in the 3D view only. */
#ifndef HERO_HAT_H
#define HERO_HAT_H
#include "hero_form.h"
#include "hero_sit.h"

#define HAT_RADIUS_M 0.262f
#define HAT_APEX_M 0.192f /* over the middle of the skull */
#define HAT_DEEP_M 0.158f /* from there down to the rim */

void hero_hat_cut(void);
/* from the frame of her skull; `sit`: whose katana it feels, or NULL */
FormFrame hero_hat_frame(const FormFrame *skull, const HeroSit *sit, float back_s);
/* `is_worn` false: out of sight, at the skull */
void hero_hat_put(FormFitting *fit, const FormFrame *hat, bool is_worn);
/* how far under the apex the cone is, so far from its axis */
float hero_hat_down_m(float out_m);
#endif
