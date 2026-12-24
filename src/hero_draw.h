/* hero_draw: her body, drawn from the skeleton in both views on her own grid (ViewOut.hero): limbs,
 * trunk and head as rounded solids with light on them, her sword, and her hair and clothes as the
 * simulation left them. A stand-in until the real drawing exists; whoever writes that replaces this
 * file, nothing else knows it. */
#ifndef HERO_DRAW_H
#define HERO_DRAW_H
#include "hero_cloth.h"
#include "hero_gait.h"
#include "hero_sit.h"
#include "hero_sword.h"
#include "view.h"

/* The side view cuts the ground at the line she walks on, and earth nearer than a part of her hides
 * it: without this the foot behind that line would vanish in the ground it stands on. */
#define HERO_SIDE_DEPTH_SHARE 0.2f

typedef struct {
    const HeroGait *gait;
    const HeroCloth *outfit;
    const HeroSword *sword;
    const HeroSit *sit; /* these two only for the 3D view; NULL: nothing of it */
    const ThrownKatana *thrown;
    bool has_hat; /* hero_hat.h */
} HeroFigure;

#define HERO_TAIL_RADIUS_M 0.056f /* of the ponytail where it is thickest */
/* a strand of hair or cloth is thickest at a third of its way; down: 0 at its root, 1 at its end */
static inline float hero_strand_radius_m(float thickest_m, float down) {
    return down <= 0      ? thickest_m * 0.75f
           : down < 0.33f ? thickest_m
                          : lerpf(thickest_m, 0, (down - 0.33f) / 0.67f);
}

/* One function for both views: the projection is all they differ in. `hers` is the frame of her own
 * grid (view_hero_frame). */
void hero_draw(const HeroFigure *her, const ViewFrame *hers, Grid *grid);
/* the skeleton alone, every bone a thin rod: what a posture is made of, without the body */
void hero_draw_bones(const HeroGait *gait, const HeroSword *sword, const ViewFrame *hers,
                     Grid *grid);
#endif
