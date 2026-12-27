/* foot_landing: when and where a foot of hers that is in the air will come down, from how she moves
 * now, and what ground there is. Only for hero_feet.c, which moves the feet. */
#ifndef FOOT_LANDING_H
#define FOOT_LANDING_H
#include "hero_feet.h"

#define FOOT_ASIDE_M 0.065f /* off the middle line, when she stands */
#define FOOT_SWING_MIN_S 0.07f /* no foot is put down again sooner than this after it is lifted */

/* 0 as its heel strikes */
float foot_landing_phase(const HeroGait *gait, int32_t side);

/* 0 for one whose time has come while it was on its way. As its heel strikes; a foot that left the
 * ground late takes its time and is down after that. If it had to leave early, a runner's takes no
 * longer than any other step and is down before. A walker's waits for its turn, unless the other
 * foot is about to let go or has done so: then it catches her. */
float foot_landing_in_s(const HeroGait *gait, const GaitStep *now, int32_t side);

/* Where she will be turned to in the middle of the time that a foot which comes down in in_s
 * stays: it steps ahead of the turn, or it would point backwards at the end of it. */
float foot_landing_heading(const HeroGait *gait, const GaitStep *now, float in_s);

/* The point under the ankle where the foot comes down: from where the body will be then, ahead by
 * the first part of its stance; and against the way she pushes, because to speed up she must lean
 * ahead of her feet: h a / g is where the ground's push goes through her centre of mass. */
Vec3 foot_landing_place(const HeroGait *gait, const GaitStep *now, int32_t side);

/* where the hip will be if she goes on like this, before it sinks */
Vec3 foot_landing_hip(const HeroGait *gait, const GaitStep *now, int32_t side, float in_s);

Vec3 foot_landing_ground(const GaitStep *now, Vec2 at);

/* The terrain, or the thing on it that carries a foot there. A foot on its way comes up over the
 * rim before the edge. */
Vec3 foot_landing_ground_near(const GaitStep *now, Vec2 at, float rim_m);

float leg_reach_m(const BodyBuild *build);

/* how far to the side of a hip so high above it an ankle can be */
float leg_level_reach(const BodyBuild *build, float height_m);

/* `at`, or the place on the way there that is `radius_m` from the middle */
Vec2 foot_landing_within(Vec2 middle, Vec2 at, float radius_m);
#endif
