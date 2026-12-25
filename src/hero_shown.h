/* hero_shown: what of her was drawn last. A hand that turns over or a sleeve that is laid over the
 * sword can want to be somewhere else at once; here she goes there from where one saw her, no
 * faster than a limb of hers moves. For the picture only: the simulation does not know. */
#ifndef HERO_SHOWN_H
#define HERO_SHOWN_H
#include "hero_form.h"

/* 6 cm between two pictures at 240 Hz: her fists reach 13 m/s in a cut */
#define SHOWN_MOST_MPS 14.4f

typedef struct {
    Vec3 *at; /* owned: the points against her hips */
    int32_t count, max;
    double time_s; /* of the simulation */
} HeroShown;

bool hero_shown_init(HeroShown *shown, int32_t vertices_max);
void hero_shown_shutdown(HeroShown *shown);
typedef struct {
    int32_t first, end;
} VertexRange;
/* All of `mesh` is hers; what is not in `moving` is no place yet, but carried by bones, and with
 * her trunk nothing jumps, or something that is thrown at her. `hips` is counted from its origin.
 * The blade alone may go faster. After a pause or a jump in time she is drawn as she is. */
void hero_shown_glide(HeroShown *shown, SolidMesh *mesh, VertexRange moving, const FormFrame *hips,
                      double time_s);
#endif
