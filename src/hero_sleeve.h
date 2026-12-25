/* hero_sleeve: the sleeves of her robe. They are not set into it: the cloth of robe and sleeve is
 * one. It leaves her trunk on a line round the shoulder (hero_dress_armhole), goes over to the arm
 * and down to a seam on the upper arm; from there on hangs the wide sleeve with its folds. */
#ifndef HERO_SLEEVE_H
#define HERO_SLEEVE_H
#include "hero_drape.h"

void hero_sleeve_cut(int32_t side);
/* where a sleeve hangs in this picture, for what must not go through it */
typedef struct {
    Vec3 middle[SLEEVE_RINGS], along[SLEEVE_RINGS]; /* of its rings on the arm */
    Vec3 bag[SLEEVE_RINGS];                         /* from there to the lower edge */
    float by_bag2[SLEEVE_RINGS];                    /* 1 by its length, squared */
} SleevePlace;
void hero_sleeve_put(FormFitting *fit, const Drape *drape, int32_t side, SleevePlace *out);
/* How far a point of something long has to go so as not to be in the sleeve nor through it: it
 * stays on the side where the point `before` it is, or goes round the edge. */
Vec3 hero_sleeve_clear(const SleevePlace *place, Vec3 at, Vec3 before);
#endif
