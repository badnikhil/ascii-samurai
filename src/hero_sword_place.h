/* hero_sword_place: where a move wants the sword: in the plane of its cut, along the ground, or in
 * the line of the sheath at her hip. */
#ifndef HERO_SWORD_PLACE_H
#define HERO_SWORD_PLACE_H
#include "hero_sword.h"

/* where the hands are on the hilt, behind the guard */
#define RIGHT_GRIP_M 0.055f
#define LEFT_GRIP_M 0.22f

typedef struct { /* in the plane of a cut: hero_sword_moves.h */
    float from_rad, arm_rad, reach_m, blade_rad;
} SwordPlace;

/* against her chest, from the middle between her shoulders */
SwordHold hero_sword_free_hold(SwordPlace place);
/* the same for a move whose plane may lie along the ground and low: SwordMove.hands_low_m */
SwordHold hero_sword_move_hold(const SwordMove *move, SwordPlace place, const BodyAxes *chest,
                               const SwordGround *ground);
/* the same as a move begins, the point raised so far above that */
SwordHold hero_sword_first_hold(const SwordMove *move, float raise_rad);
/* a learnt move at that time; between two moments, and in the last one from then on */
SwordMoment hero_sword_moment(const SwordMove *move, float time_s);
/* such a hold in the world, moved so far that the blade goes over her hat, not through it */
SwordHold hero_sword_over_hat(const Skeleton *body, SwordHold hold);
Vec3 hero_shoulders_middle(const Skeleton *body);
/* what the channels of the sword say now, against her chest */
SwordHold hero_sword_wanted_hold(const HeroSword *sword, const Skeleton *body);
Sheath hero_sword_sheath_now(const HeroSword *sword, const Skeleton *body);
/* how the ground lies under her */
SwordGround hero_sword_ground_under(const Skeleton *body, const Terrain *terrain);
#endif
