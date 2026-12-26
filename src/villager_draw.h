/* villager_draw: the villagers in the two flat views: a figure of the height and breadth of each,
 * and its shadow. The 3D picture has villager_mesh.h. */
#ifndef VILLAGER_DRAW_H
#define VILLAGER_DRAW_H
#include "hero_shadow.h"
#include "view.h"
#include "villagers.h"

void villagers_draw_topdown(const Villagers *folk, const ViewFrame *frame, ViewOut *out);
void villagers_draw_side(const Villagers *folk, const ViewFrame *frame, ViewOut *out);
void villagers_cast_shadows(const Villagers *folk, float alpha, Shadows *out);
#endif
