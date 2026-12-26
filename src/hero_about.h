/* hero_about: how she turns about, when HeroPace.turn_about_s says how long that takes: who runs
 * brakes first; then she stops on her feet, and hips and feet come round while she sets off. */
#ifndef HERO_ABOUT_H
#define HERO_ABOUT_H
#include "hero.h"

/* the velocity to push for, on the way to the wanted one; begins to turn her about when that is
 * behind her */
Vec2 hero_about_steer(Hero *hero, Vec2 vel, Vec2 wanted);
/* false: she is not turning about */
bool hero_about_turn(Hero *hero, Vec2 wanted, float dt_s);
#endif
