/* hero_shadow: the forms of her body, for her shadow. */
#ifndef HERO_SHADOW_H
#define HERO_SHADOW_H
#include "hero_body.h"
#include "shadow.h"

/* every part of the body table as a rod; what hangs on her or is in her hand adds itself */
void hero_cast_shadow(const Skeleton *body, float alpha, Shadows *shadows);
#endif
