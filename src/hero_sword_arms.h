/* hero_sword_arms: her arms on the sword: her hands stay on the hilt, and it stays within their
 * reach. */
#ifndef HERO_SWORD_ARMS_H
#define HERO_SWORD_ARMS_H
#include "hero_sword.h"

/* her idle left hand from the mouth of the sheath: on the hilt she wears */
#define HAND_RESTS_UP_M 0.10f

/* her wrists, elbows and hands to where they hold the sword and the mouth of the sheath */
void hero_sword_put_hands(const HeroSword *sword, Skeleton *body);
/* her right arm when it holds a sword that is there */
SwordArm hero_sword_arm(const Skeleton *body, Vec3 base, const BodyAxes *sword);
/* such a hold, turned about her right palm until the left one has room by that forearm */
SwordHold hero_sword_off_forearm(const Skeleton *body, SwordHold hold, float left_holds);
/* The hands stay on the hilt and the arms as long as they are: a sword further away than that comes
 * nearer, as far as each hand holds it, and one that passes too close by a shoulder keeps off. */
Vec3 hero_sword_pull_into_reach(const HeroSword *sword, const Skeleton *body, Vec3 base);
#endif
