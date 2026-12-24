/* hero_sword_draw: what is seen of the sword: its parts, for whoever draws her body, and the bright
 * arc a fast blade leaves in the air for a moment. */
#ifndef HERO_SWORD_DRAW_H
#define HERO_SWORD_DRAW_H
#include "hero_body.h"
#include "hero_sword.h"
#include "view.h"

#define SWORD_RODS 8

/* The arc is bright for a tip this fast and nothing below; it fades within SWORD_ARC_STEPS. */
#define SWORD_ARC_FROM_MPS 10.0f
#define SWORD_ARC_FULL_MPS 17.0f
#define SWORD_ARC_STEPS 8.0f
#define SWORD_ARC_ROOT 0.42f /* the part of the blade nearer to the guard leaves none */

typedef struct {
    Vec3 a, b;
    float radius_m;
    BodyStuff stuff;
} SwordRod;

/* the sheath, the hilt, the guard and as much of the blade as is out; returns how many */
int32_t hero_sword_rods(const HeroSword *sword, float alpha, SwordRod out_rods[SWORD_RODS]);
/* how much of the blade is out of the sheath, 0 .. BLADE_M */
float hero_sword_out_m(const SwordHold *hold, const Sheath *sheath);
/* on her own grid, after her body */
void sword_trail_draw(const HeroSword *sword, const ViewFrame *hers, Grid *grid);
/* For debugging: all that the blade cut over in the steps it remembers, every step in another
 * colour than the one before, on the grid of the figures; and a cross where it struck something. */
void sword_sweeps_draw(const HeroSword *sword, const ViewFrame *frame, Grid *fine);
#endif
