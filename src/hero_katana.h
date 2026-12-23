/* hero_katana: her sword as it is seen: a slim curved blade with a ridge, the guard, the hilt with
 * its wrapping, and the lacquered sheath with its cord. */
#ifndef HERO_KATANA_H
#define HERO_KATANA_H
#include "hero_body.h"
#include "hero_form.h"
#include "hero_sword.h"

void hero_katana_cut(void);
void hero_katana_put(FormFitting *fit, const HeroSword *sword, const BodyAxes *pelvis, float alpha);
#endif
