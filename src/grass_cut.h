/* grass_cut: a blade in the grass. What its edge passes with enough speed, it cuts at the height it
 * passes; what it meets too slowly, or with its flat, it pushes aside. */
#ifndef GRASS_CUT_H
#define GRASS_CUT_H
#include "clippings.h"
#include "cut.h"
#include "grass.h"
#include "terrain.h"

/* The work to cut through grass, by the area of the cut. Single stems of ryegrass took 3 to 9 kJ/m2
 * on average and up to 23. TO CHECK: read in the abstract of a review of forage chopping only. */
#define GRASS_CUT_J_PER_M2 10e3f

/* How fast an edge must be to cut a shoot that nothing holds but its root, so far up its length.
 * Only its own inertia keeps it from giving way: struck at the height h it is as heavy as
 * m L^2 / (3 h^2), and half of that times v^2 must do the work of the cut. The thickness cancels.
 * Turf of 10 cm needs 27 m/s near its tips, meadow of 90 cm 9, which is the right
 * order: disc mowers run at more, a scythe at some 15 to 20 (from memory, not looked up). A supple
 * shoot is no rod, so further down than GRASS_GIVES_FROM it becomes no easier. */
#define GRASS_GIVES_FROM 0.3f
static inline float grass_cut_mps(float share_up, float length_m) {
    const float up = share_up > GRASS_GIVES_FROM ? share_up : GRASS_GIVES_FROM;
    return up * sqrtf(6 * GRASS_CUT_J_PER_M2 / (GRASS_KG_M3 * length_m));
}

/* After grass_step. `cut`: the way of the blade in this step; one without energy only pushes. What
 * the cuts take is claimed from it, the tops go to `clippings`, and grass->mown tells of it. */
void grass_step_cuts(Grass *grass, BladeCut *cut, const Terrain *terrain, Clippings *clippings);
#endif
