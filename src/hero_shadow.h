/* hero_shadow: the forms of her body, her clothes and her sword, for her shadow. */
#ifndef HERO_SHADOW_H
#define HERO_SHADOW_H
#include "hero_draw.h"
#include "shadow.h"

/* Every part of the body table as a rod, then hair and clothes by OutfitPart, then the sheath, the
 * hilt and as much of the blade as is out. */
void hero_cast_shadow(const HeroFigure *her, float alpha, Shadows *shadows);
#endif
