/* hero_hat: a kasa, the wide shallow hat of plaited bamboo that wanderers wear low over their eyes.
 * It sits on her head as a rigid form of its own, throws its shade on what is under it (hat_leaves
 * in common.glsl), and trembles when a blow goes past it. Seen in the 3D view only. */
#ifndef HERO_HAT_H
#define HERO_HAT_H
#include "hero_body.h"
#include "hero_form.h"
#include "hero_sit.h"

#define HAT_RADIUS_M 0.262f
#define HAT_APEX_M 0.192f /* over the middle of the skull */
#define HAT_DEEP_M 0.158f /* from there down to the rim */

void hero_hat_cut(void);
/* from the frame of her skull; `sit`: whose katana it feels, or NULL */
FormFrame hero_hat_frame(const FormFrame *skull, const HeroSit *sit, float back_s);
/* It is only tied on: it lags when her head starts, stops or is flung about, and leans with her. */
typedef struct {
    Vec3 at, goes; /* her head, metres and, evened out, m/s */
    Vec3 turn;     /* of the hat against her head: axis times radians */
    Vec3 turns;    /* a second */
    double then_s;
} HatSway;
/* to the picture at `now_s`, with her body as it is in it */
void hero_hat_sway(HatSway *sway, const BodyPose *pose, double now_s);
FormFrame hero_hat_turned(FormFrame hat, Vec3 turn);
/* `is_worn` false: out of sight, at the skull */
void hero_hat_put(FormFitting *fit, const FormFrame *hat, bool is_worn);
/* how far under the apex the cone is, so far from its axis */
float hero_hat_down_m(float out_m);
#endif
