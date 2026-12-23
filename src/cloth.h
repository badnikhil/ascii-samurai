/* cloth: hair, ribbons and pieces of cloth as points of mass that links hold together: position
 * based dynamics (Mueller et al. 2007) in many small steps with one pass over the links each
 * (Macklin et al. 2019), which stretches less than a few steps with many passes at the same cost.
 *
 * A piece is a sheet of nodes in columns that hang from its first rows, which somebody holds. One
 * column is a strand of hair or a ribbon. Cloth folds freely but does not stretch, so a link has a
 * longest length and a shortest one: the rows of a pleated skirt open as far as the cloth is wide
 * and close as far as the pleats are thick.
 *
 * Who owns the cloth runs the step, because only he knows what the cloth lies against:
 *   cloth_begin_step, then CLOTH_SUBSTEPS times: cloth_fall, cloth_hold_links, his own contacts
 *   (cloth_push_out), cloth_end_substep.
 * No mass appears, only ratios: gravity does not care, and drag comes as drag_per_m. */
#ifndef CLOTH_H
#define CLOTH_H
#include <stdbool.h>
#include <stdint.h>

#include "vec.h"

#define CLOTH_SUBSTEPS 8
#define CLOTH_NODES_MAX 160
#define CLOTH_LINKS_MAX 800
#define CLOTH_PIECES_MAX 8

typedef struct { /* node (col, row) is first + col + row * cols; row 0 is the uppermost */
    int32_t first;
    int32_t cols, rows;
    bool closed;         /* the last column is joined to the first, as in a skirt */
    int32_t held_rows;   /* so many rows from the top are held: they go where they are put */
    float fold;          /* how near two columns may come, as a share of the open cloth, 0..1 */
    float bend;          /* how near a node may come to the next but one: 0 limp, 1 a board */
    float drag_per_m;    /* 1/2 * air density * drag coefficient * area / mass */
    float damping_per_s; /* the friction inside it, against its own shape swinging */
} ClothPiece;

typedef struct {
    int16_t a, b;
    float shortest_m, longest_m;
} ClothLink;

/* Writes the links of a piece whose nodes lie at `open` (the whole array of the cloth, so that
 * open[piece->first] is the first of the piece) when the cloth is spread out, and returns how many
 * there are; `links` has room for 6 per node. L is the distance of the two nodes in `open`.
 * In this order:
 *   across    a row, node to its neighbour:          fold * L .. L
 *   diagonals of every cell, both:                   0 .. L
 *   stiffness across, a node to the next but one:    bend * fold * L .. no limit (INFINITY)
 *   stiffness along, a node to the next but one:     bend * L .. no limit
 *   along     a column, node to the one below it:    L .. L, the uppermost row first
 * Across a closed piece all of it goes on from the last column to the first; an open one ends
 * there. A link between two held nodes is left out. Within a kind: row by row, col by col. */
int32_t cloth_links_of(const ClothPiece *piece, const Vec3 *open, ClothLink *links);
#endif
