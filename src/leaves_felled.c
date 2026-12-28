/* The leaves of a felled tree: some are torn off on the way down, and as the crown hits the ground
 * a cloud of them flies up. */
#include <math.h>

#include "leaves_parts.h"
#include "tree_dress.h"

/* All by eye, for a crown of CROWN_M2 in full leaf. */
#define CROWN_M2 6.0f
#define TORN_PER_M 14.0f   /* for each metre that its tip goes through the air */
#define BURSTS_STEPS 14    /* the burst lasts so long */
#define BURSTS_LEAVES 260
#define OUT_MPS 4.5f       /* they fly out of the crown so fast at most */
#define UP_MPS 4.5f
#define GOES_ALONG 0.35f   /* with the speed of the bough they were on */

static void shed(Leaves *leaves, const Sim *sim, const WoodPiece *piece, bool bursts);

void leaves_from_felled(Leaves *leaves, const Sim *sim) {
    const int32_t day = sim_clock(sim)->day_of_year;
    for (int32_t i = 0; i < wood_count(&sim->wood); i++) {
        const WoodPiece *piece = &sim->wood.pieces[i];
        if (piece->tree.bough_count == 0 || piece->is_asleep) {
            continue;
        }
        const Tree *tree = &sim->trees.items[piece->tree.number];
        const int32_t landed = piece->tree.landed_steps;
        const bool bursts = landed > 0 && landed <= BURSTS_STEPS;
        const float tip_mps =
            vec3_len(wood_spin_of(piece, piece->momentum)) * piece->reach_m +
            vec3_len(piece->vel_mps);
        const float torn = TORN_PER_M * tip_mps * SIM_DT_S;
        const float size = tree_crown_m2(tree) / CROWN_M2 * tree_dress(tree, day).leaves;
        const float many = size * (bursts ? (float)BURSTS_LEAVES / BURSTS_STEPS : torn);
        for (int32_t k = (int32_t)(many + leaf_chance(leaves)); k > 0; k--) {
            shed(leaves, sim, piece, bursts);
        }
    }
}

static void shed(Leaves *leaves, const Sim *sim, const WoodPiece *piece, bool bursts) {
    const int32_t nth = (int32_t)(leaf_chance(leaves) * (float)piece->tree.bough_count);
    const FelledBough *bough = &piece->tree.boughs[nth % piece->tree.bough_count];
    const Vec3 middle = wood_from_piece(piece, bough->at);
    const float turn = TAU_F * leaf_chance(leaves), out = leaf_chance(leaves);
    const Vec3 off = { cosf(turn) * out, sinf(turn) * out, leaf_chance(leaves) - 0.3f };
    Vec3 at = vec3_add(sim->wood.origin, vec3_add(middle, vec3_scale(off, 1.4f * bough->half_m)));
    at.z = fmaxf(at.z, terrain_height(&sim->terrain, at.x, at.y) + 0.05f);
    const int32_t day = sim_clock(sim)->day_of_year;
    const Tree *tree = &sim->trees.items[piece->tree.number];
    Leaf leaf = leaf_new(leaf_kind_of(tree, day), at, day, hash_u32(++leaves->made ^ tree->seed));
    const Vec3 arm = vec3_sub(middle, piece->at);
    const Vec3 goes =
        vec3_add(piece->vel_mps, vec3_cross(wood_spin_of(piece, piece->momentum), arm));
    leaf.vel_mps = vec3_scale(goes, GOES_ALONG);
    if (bursts) {
        leaf.vel_mps = vec3_add(leaf.vel_mps, (Vec3){ OUT_MPS * off.x, OUT_MPS * off.y,
                                                      UP_MPS * leaf_chance(leaves) });
    }
    leaf.is_fresh = true;
    leaves->fresh_count += leaf_fly(leaves, &leaf);
}
