/* scene_lane: the lane as other scenes start in it. */
#ifndef SCENE_LANE_H
#define SCENE_LANE_H
#include "footing.h"
#include "lane_set.h"

void scene_lane_setup(Sim *sim); /* by night, the door of the house shut */
bool scene_lane_paved_at(Vec2 at_m, FootingKind *out_kind);
#endif
