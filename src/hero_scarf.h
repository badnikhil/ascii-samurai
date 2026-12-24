/* hero_scarf: the red scarf wound round her neck and lower face, and the knot at her back that its
 * two ends hang from (those are cloth: hero_drape.c). It is painted by assets/look/stuff.glsl. */
#ifndef HERO_SCARF_H
#define HERO_SCARF_H
#include "hero_dress.h"

void hero_scarf_cut(void);
void hero_scarf_put(FormFitting *fit, const TrunkFrames *trunk);
#endif
