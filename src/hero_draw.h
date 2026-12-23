/* hero_draw: her body, drawn from the skeleton in both views on her own grid (ViewOut.hero): limbs,
 * trunk and head as rounded solids with light on them, a ponytail that does not move by itself, and
 * her sword. A stand-in in plain fitted clothes until the real drawing exists; whoever
 * writes that replaces this file, nothing else knows it. */
#ifndef HERO_DRAW_H
#define HERO_DRAW_H
#include "hero_gait.h"
#include "hero_sword.h"
#include "view.h"

/* The side view cuts the ground at the line she walks on, and earth nearer than a part of her hides
 * it: without this the foot behind that line would vanish in the ground it stands on. */
#define HERO_SIDE_DEPTH_SHARE 0.2f

/* One function for both views: the projection is all they differ in. `hers` is the frame of her own
 * grid (view_hero_frame). */
void hero_draw(const HeroGait *gait, const HeroSword *sword, const ViewFrame *hers, Grid *grid);
/* the skeleton alone, every bone a thin rod: what a posture is made of, without the body */
void hero_draw_bones(const HeroGait *gait, const HeroSword *sword, const ViewFrame *hers,
                     Grid *grid);
#endif
