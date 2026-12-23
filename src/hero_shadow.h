/* hero_shadow: the forms of her body and of her sword, for her shadow. */
#ifndef HERO_SHADOW_H
#define HERO_SHADOW_H
#include "hero_body.h"
#include "hero_sword.h"
#include "shadow.h"

/* every part of the body table as a rod */
void hero_cast_shadow(const Skeleton *body, float alpha, Shadows *shadows);
/* the sheath, the hilt and as much of the blade as is out */
void hero_cast_sword_shadow(const HeroSword *sword, float alpha, Shadows *shadows);
#endif
