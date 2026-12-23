/* hero_draw: her body, drawn from the skeleton in both views on her own grid (ViewOut.hero): limbs,
 * trunk and head as rounded solids with light on them, a sheathed sword that does not move by
 * itself, and her hair and clothes as the simulation left them. A stand-in until the real drawing
 * exists; whoever writes that replaces this file, nothing else knows it. */
#ifndef HERO_DRAW_H
#define HERO_DRAW_H
#include "hero_cloth.h"
#include "hero_gait.h"
#include "view.h"

/* One function for both views: the projection is all they differ in. `hers` is the frame of her own
 * grid (view_hero_frame). */
void hero_draw(const HeroGait *gait, const HeroCloth *outfit, const ViewFrame *hers, Grid *grid);
/* the skeleton alone, every bone a thin rod: what a posture is made of, without the body */
void hero_draw_bones(const HeroGait *gait, const ViewFrame *hers, Grid *grid);
#endif
