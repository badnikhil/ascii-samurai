/* ground_sea: what the sea and the edge it washes look like, cell by cell, from above and cut open.
 * It is the part of the ground that moves; the rest is ground_look.h. */
#ifndef GROUND_SEA_H
#define GROUND_SEA_H
#include <stdint.h>

#include "clock.h"
#include "ground_look.h"
#include "ground_palette.h"

/* the time that ground_look_waves takes, `alpha` between two steps; it starts again every 64 s
 * without a jump in the picture */
float ground_wave_s(const SimClock *clock, float alpha);

/* codes -> indices into the palette */
void ground_look_waves(const LookLattice *lattice, float wave_s, LookSpan span,
                       const LookCode *codes, int32_t *out_cells);

/* what ground_section_row is for the ground, for the water, deep_m below its surface, and for the
 * row of the surface itself; they need neither soil nor material */
void ground_section_sea(const LookLattice *lattice, float wave_s, LookSpan span, CutRow row,
                        int32_t *cells);
void ground_section_waves(const LookLattice *lattice, float wave_s, LookSpan span, CutRow row,
                          int32_t *cells);

/* the colour of calm water so deep below the surface, as the paper of its cells shows it */
Rgb ground_sea_colour(const GroundPalette *palette, float deep_m);
#endif
