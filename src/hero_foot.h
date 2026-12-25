/* hero_foot: her legs under the hakama, and her feet in split socks and straw sandals. */
#ifndef HERO_FOOT_H
#define HERO_FOOT_H
#include "hero_body.h"
#include "hero_form.h"

void hero_foot_cut(int32_t side);
/* where her clothes cover it all */
void hero_foot_hide(FormFitting *fit, Vec3 at);
void hero_foot_put(FormFitting *fit, int32_t side, const BodyPose *pose);
#endif
