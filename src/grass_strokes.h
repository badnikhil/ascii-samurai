/* grass_strokes: blades as lines of glyphs on the figure grid. grass_draw.c works out where the
 * blades of a row stand and how they lean, this puts them on the picture. */
#ifndef GRASS_STROKES_H
#define GRASS_STROKES_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "view.h"

#define BATCH_BLADES 256 /* blades that are worked out at a time */

typedef struct {
    Rgb colour;
    float share; /* times the share of blades that is drawn */
} SpeciesLook;

/* The blades of some tufts of one row. They go through the steps of draw_batch together, a field
 * per quantity, so that the arithmetic is done for four blades at a time. */
typedef struct {
    int32_t count, iy;
    bool has_lying;  /* a trodden tuft is among them */
    uint64_t beside; /* the obstacles near any of their tufts, a bit each */
    /* add_tuft: from the tuft */
    int32_t ix[BATCH_BLADES], nth[BATCH_BLADES];
    const SpeciesLook *look[BATCH_BLADES];
    float length_m[BATCH_BLADES], full_length_m[BATCH_BLADES];
    float lean_x[BATCH_BLADES], lean_y[BATCH_BLADES], rate_x[BATCH_BLADES], rate_y[BATCH_BLADES];
    /* shape_blades, then lay_down and bend_around for the few that they move: the blade's own */
    float rest_x[BATCH_BLADES], rest_y[BATCH_BLADES]; /* how it leans at rest */
    float bent_x[BATCH_BLADES], bent_y[BATCH_BLADES]; /* and how now */
    float straight[BATCH_BLADES]; /* 1 a straight line, 0 upright at the foot and curving over */
    float seen_through_m[BATCH_BLADES]; /* seen though something stands so near before it */
    float blade_m[BATCH_BLADES];
    float foot_x[BATCH_BLADES], foot_y[BATCH_BLADES];
    float tip_east[BATCH_BLADES], tip_north[BATCH_BLADES], tip_up[BATCH_BLADES];
    float width[BATCH_BLADES], tone[BATCH_BLADES], brightness[BATCH_BLADES];
    /* stand_on_ground, and in the side view stand_in_side_view */
    float ground_m[BATCH_BLADES];
    uint8_t flags[BATCH_BLADES];
    bool is_out[BATCH_BLADES]; /* of the slab: not drawn */
    bool is_mat[BATCH_BLADES]; /* one of many that lie, seen edge-on */
} BladeBatch;

/* those that are not out of the slab, where nothing nearer is on the grid already */
void grass_draw_strokes(const BladeBatch *batch, const ViewFrame *frame, Grid *grid);
#endif
