/* grass_wind: how the wind bends grass. Every awake tuft feels the wind of the log profile at its
 * own height, less in the lee of a taller neighbour, and is given the lean at which its stiffness
 * holds that drag. The waves that cross a meadow are the gusts of the wind field, seen through the
 * inertia of the tufts. */
#ifndef GRASS_WIND_H
#define GRASS_WIND_H
#include "grass.h"
#include "wind.h"

/* The wind at its tip that holds an uncut tuft at 45 degrees. A shoot is a cantilever with the drag
 * of a flat plate along its length: lean = 1.55 q / (w^2 m L), with q = 0.6 kg/m^3 * 2 * U^2,
 * w = GRASS_SWAY_MPS * TAU / L and m, its mass per area, 700 kg/m^3 * 0.003 L. The length cancels:
 * 0.79 rad at 4.7 m/s. */
#define GRASS_WIND_45_MPS 5.0f
/* A tuft right behind one that is taller by more than this feels only that share of the wind. */
#define GRASS_LEE_TALLER_CM 5
#define GRASS_LEE_SPEED 0.6f

/* The lean in rad under a drag of drag_ratio = (U / U45)^2. A stiff rod would lean atan(ratio), but
 * leaves fold and stream along the wind: from 45 degrees on the drag grows with U^1.3 only (a Vogel
 * exponent of -0.7, as measured on giant reed). This one curve is within 1.5 degrees of both, and
 * stays below 1.45 rad. */
static inline float grass_wind_lean_rad(float drag_ratio) {
    return drag_ratio * (1 + 3.5f * drag_ratio) /
           (1 + 2.5f * drag_ratio + 2.43f * drag_ratio * drag_ratio);
}

/* The wind field has gusts of 5 m and more. The eddies among the blades are much smaller and make
 * neighbours tremble out of step: turf follows them, tall grass is too slow to. They drift with the
 * air like the gusts, or the meadow would show a second set of waves at a speed of its own. The
 * spread is of the wind at the tuft. In the open it would be 0.3, but that shakes a quarter of all
 * strokes to another cell in every frame, and the waves drown in it. */
#define GRASS_EDDY_SPREAD 0.10f

void grass_eddies_init(GrassEddies *eddies, uint32_t seed);
/* Writes the target and the air of every awake tuft. The step order is ground_step, this, then
 * whoever else bends grass and changes the targets that it finds, then grass_step. */
void grass_step_wind(Grass *grass, const WindField *wind);
#endif
