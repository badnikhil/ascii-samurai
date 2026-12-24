/* hero_sword_hold: the inside of hero_sword: where the sword is and her hands on it, once her trunk
 * and legs are in their place. */
#ifndef HERO_SWORD_HOLD_H
#define HERO_SWORD_HOLD_H
#include "hero_sword.h"

typedef struct { /* in the plane of a cut: hero_sword_moves.h */
    float from_rad, arm_rad, reach_m, blade_rad;
} SwordPlace;

/* what is left of a value that dies away while she gathers for a move: at_first and changing by
 * `rate` a second as the move began */
float hero_sword_left_over(const HeroSword *sword, float at_first, float rate);
/* What a pressed key adds to what is `way` off and changes by `rate`, given their products: the
 * share of the way that it closes in a second. */
float hero_sword_kick(const HeroSword *sword, float way_by_rate, float way_sq);
/* how long the free blade turns at full speed to where a move begins; 0 for one in line with the
 * sheath */
float hero_sword_turn_s(const HeroSword *sword, SwordMoveId id);
/* against her chest, from the middle between her shoulders */
SwordHold hero_sword_free_hold(SwordPlace place);
/* the same for a move whose plane may lie along the ground and low: SwordMove.hands_low_m */
SwordHold hero_sword_move_hold(const SwordMove *move, SwordPlace place, const BodyAxes *chest,
                               const SwordGround *ground);
Vec3 hero_shoulders_middle(const Skeleton *body);
/* a move begins now, `kick` of its whole way per gather_s faster than what she did before */
void hero_sword_begin(HeroSword *sword, SwordMoveId id, float kick);
/* All that the blade had, `had_j`, is used up. With much of it the blade is held fast where it is
 * now, until stuck_s is over or she goes away; with little the blow is over and nothing holds it.
 */
void hero_sword_stick(HeroSword *sword, float had_j);
/* the sword where the channels say, at rest: nothing of what was before */
void hero_sword_lay_in(HeroSword *sword, const Skeleton *body);
#endif
