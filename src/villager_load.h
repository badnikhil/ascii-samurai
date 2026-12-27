/* villager_load: what a villager carries, and his arms to it, after his gait's step. The stick is a
 * third foot: it stands where it was put down until the next step takes it along. The baskets hang
 * from the pole on ropes and swing by themselves. */
#ifndef VILLAGER_LOAD_H
#define VILLAGER_LOAD_H
#include "villagers.h"

#define VILLAGER_STICK_M 0.95f
#define VILLAGER_BROOM_M 1.45f
#define VILLAGER_TAPER_M 1.15f
#define VILLAGER_POLE_M 1.70f   /* a tenbin-bo */
#define VILLAGER_ROPE_M 0.80f   /* from the pole to the knot over a basket */
#define VILLAGER_BASKET_M 0.26f /* from the knot to the bottom of the basket */

/* as he stands; everything at rest */
void villager_load_take(Villager *v, const Terrain *terrain);
void villager_load_step(Villager *v, const Terrain *terrain, float dt_s);
/* how his trunk turns and bends with the strokes of the broom, and as he draws water */
float villager_work_twist_rad(const Villager *v);
float villager_work_bow_rad(const Villager *v);

typedef struct { /* the way he goes, level */
    Vec3 fwd, left;
} VillagerFacing;
VillagerFacing villager_facing(const Villager *v);
/* the wrist there, or as near as the arm is long; the elbow down, back and out */
void villager_arm_to(Villager *v, int32_t side, Vec3 wrist, Vec3 fingers);
#endif
