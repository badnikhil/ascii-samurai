/* hero_sleeve: the sleeves of her robe. They are not set into it: the cloth of robe and sleeve is
 * one. It leaves her trunk on a line round the shoulder (hero_dress_armhole), goes over to the arm
 * and down to a seam on the upper arm; from there on hangs the wide sleeve with its folds. */
#ifndef HERO_SLEEVE_H
#define HERO_SLEEVE_H
#include "hero_drape.h"

void hero_sleeve_cut(int32_t side);
void hero_sleeve_put(FormFitting *fit, const Drape *drape, int32_t side);
#endif
