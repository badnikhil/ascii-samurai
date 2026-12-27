#include "blade_edge.h"

#include "fnv.h"

/* TASTE, as no measurement of a katana was found: some thirty whole blows of 100 J into a post, or
 * four on stone, take a keen edge off altogether. */
#define WOOD_WEARS_PER_J (1 / 3000.0f)
#define STONE_WEARS_PER_J (1 / 400.0f)
/* a blunt blade takes about two and a half times the energy for a cut: TASTE */
#define BLUNT_COSTS 1.5f

void blade_edge_wear(BladeEdge *edge, const HeroSword *sword, const Colliders *colliders) {
    const BladeStrike *strike = &sword->last_strike;
    if (sword->steps_since_strike != 0 || strike->kind == STRIKE_NONE) {
        return;
    }
    const bool is_cut = strike->collider != COLLIDER_NONE &&
                        colliders_get(colliders, strike->collider)->surface.cut_j_per_m2 > 0;
    const float worn = strike->energy_j * (is_cut ? WOOD_WEARS_PER_J : STONE_WEARS_PER_J);
    for (int32_t side = 0; side < EDGE_SIDES; side++) {
        edge->worn[side] = clampf(edge->worn[side] + worn, 0, 1);
    }
}

/* An edge is where two sides meet: with only one of them ground a burr stands on it, and it cuts as
 * the worse one does. */
float blade_edge_blunt(const BladeEdge *edge) {
    return BLUNT_COSTS * fmaxf(edge->worn[0], edge->worn[1]);
}

float blade_edge_shine(const BladeEdge *edge) {
    return 1 - 0.5f * (edge->worn[0] + edge->worn[1]);
}

uint32_t blade_edge_hash(const BladeEdge *edge) {
    return fnv1a_bytes(FNV1A_OFFSET_BASIS, edge->worn, sizeof edge->worn);
}
