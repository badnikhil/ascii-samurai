/* hero_hakama: her hakama as it is drawn: the smooth cloth over her hips, its pleats, the lining at
 * the hem. */
#ifndef HERO_HAKAMA_H
#define HERO_HAKAMA_H
#include "hero_drape.h"

void hero_hakama_cut(void);
void hero_hakama_put(FormFitting *fit, const Drape *drape);
/* Where `at` lies when it is not to go into her hips: the ends of the sash lie on the hakama as it
 * is drawn, not on the slimmer one of the cloth. */
Vec3 hero_hakama_beside_hips(const BodyAxes *axes, Vec3 pelvis, Vec3 at);
#endif
