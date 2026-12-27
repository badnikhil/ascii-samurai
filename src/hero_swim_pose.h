/* hero_swim_pose: how she looks in the water, all of it in this one place: the breaststroke with
 * the head up, as samurai swam in their clothes; treading water with hands and legs; and wading
 * with her arms held clear of the water. Recorded movement may replace the tables in the .c file:
 * nobody else knows them. */
#ifndef HERO_SWIM_POSE_H
#define HERO_SWIM_POSE_H
#include "hero_swim.h"
#include "skeleton.h"

/* 0..1: how far her arms are the swimmer's or held clear of the water: her hands are not free */
float hero_swim_takes_arms(const HeroSwim *swim, float feet_m);
/* Lays the swimmer's posture over the joints that the gait has just worked out, by swim->share;
 * `feet_m` is the height of her Entity. After hero_gait_step. */
void hero_swim_pose(Skeleton *body, const HeroSwim *swim, float heading_rad, float feet_m);
#endif
