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

#define CLOTH_SUBSTEPS 5
#define CLOTH_FRICTION 0.3f         /* cloth on cloth */
#define CLOTH_DRAG_COEFFICIENT 1.2f /* of a flat plate, and near enough of a rough round strand */
#define CLOTH_NODES_MAX 256
#define CLOTH_PIECES_MAX 10
#define CLOTH_LINKS_PER_NODE 6 /* at most: across 1, diagonals 2, stiffness 2, along 1 */
#define CLOTH_LINKS_MAX (CLOTH_NODES_MAX * CLOTH_LINKS_PER_NODE)

typedef struct { /* node (col, row) is first + col + row * cols; row 0 is the uppermost */
    int32_t first;
    int32_t cols, rows;
    bool closed;         /* the last column is joined to the first, as in a skirt */
    int32_t held_rows;   /* so many rows from the top are held: they go where they are put */
    float fold;          /* how near two columns may come, as a share of the open cloth, 0..1 */
    float bend;          /* how near a node may come to the next but one: 0 limp, 1 a board */
    float drag_per_m;    /* 1/2 * air density * drag coefficient * area / mass */
    float streams_per_m; /* the same of wind that goes along a sheet: it draws the sheet straight */
    float damping_per_s; /* the friction inside it, against its own shape swinging */
} ClothPiece;

typedef struct {
    int16_t a, b;
    float shortest_m, longest_m;
} ClothLink;

/* Writes the links of a piece whose nodes lie at `open` (the whole array of the cloth, so that
 * open[piece->first] is the first of the piece) when the cloth is spread out, and returns how many
 * there are; `links` has room for CLOTH_LINKS_PER_NODE for each node. L is the distance of the two
 * nodes in `open`.
 * In this order:
 *   across    a row, node to its neighbour:          fold * L .. L
 *   diagonals of every cell, both:                   0 .. L
 *   stiffness across, a node to the next but one:    bend * fold * L .. no limit (INFINITY)
 *   stiffness along, a node to the next but one:     bend * L .. no limit
 *   along     a column, node to the one below it:    L .. L, the uppermost row first
 * Across a closed piece all of it goes on from the last column to the first; an open one ends
 * there. A link between two held nodes is left out. Within a kind: row by row, col by col. */
int32_t cloth_links_of(const ClothPiece *piece, const Vec3 *open, ClothLink *links);

/* All positions are metres from a point the owner chooses, near the cloth: in a small step a node
 * falls by less than the last digit of a float that counts a kilometre. */
typedef struct {
    int32_t piece_count, node_count, link_count;
    ClothPiece pieces[CLOTH_PIECES_MAX];
    ClothLink links[CLOTH_LINKS_MAX];
    float lightness[CLOTH_NODES_MAX]; /* 1 / its share of the mass of a piece; 0: it is held */
    float open_m2[CLOTH_NODES_MAX];   /* of a sheet round a node when it is spread out */
    float below_m[CLOTH_NODES_MAX];   /* how far below the node above it hangs when spread out */
    Vec3 pos[CLOTH_NODES_MAX], vel_mps[CLOTH_NODES_MAX];
    Vec3 prev[CLOTH_NODES_MAX]; /* a step ago, for render interpolation */

    /* what the owner writes after cloth_begin_step, for this step */
    Vec3 held_to[CLOTH_NODES_MAX];      /* where a held node is at its end */
    Vec3 air_mps[CLOTH_NODES_MAX];      /* the wind there */
    float soaked;                       /* the water in it, as a share of its own mass; 0: dry */
    float caught_mps[CLOTH_PIECES_MAX]; /* how fast air flows into a closed piece from below, where
                                           it stops and pushes from inside */
    /* within a step */
    Vec3
        facing[CLOTH_NODES_MAX]; /* unit: along a strand, square to a sheet (out of a closed one) */
    float spread[CLOTH_NODES_MAX]; /* how much of its cloth is open to the air, 0..1 */
    Vec3 before[CLOTH_NODES_MAX];  /* at the start of the substep */
} Cloth;

/* Adds a piece with its nodes at `open`, in the order of ClothPiece; `first` is filled in. The
 * lengths of its links are those of this shape. */
void cloth_add(Cloth *cloth, ClothPiece piece, const Vec3 *open);
void cloth_begin_step(Cloth *cloth);
void cloth_fall(Cloth *cloth, int32_t substep, float dt_s); /* dt_s: of the whole step */
void cloth_hold_links(Cloth *cloth);
void cloth_end_substep(Cloth *cloth, float dt_s);
uint32_t cloth_hash(const Cloth *cloth);

/* A contact: the node goes to `outside`, the nearest place that is free, and rubs against what is
 * there and has itself moved by `carried` in this substep. */
static inline void cloth_push_out(Cloth *cloth, int32_t node, Vec3 outside, Vec3 carried) {
    const Vec3 push = vec3_sub(outside, cloth->pos[node]);
    const float depth_m = vec3_len(push);
    Vec3 slip = vec3_sub(vec3_sub(outside, cloth->before[node]), carried);
    if (depth_m > 0) { /* only along the surface */
        slip = vec3_sub(slip, vec3_scale(push, vec3_dot(slip, push) / (depth_m * depth_m)));
    }
    const float slip_m = vec3_len(slip), grip_m = CLOTH_FRICTION * depth_m;
    const float stopped = slip_m > grip_m ? grip_m / slip_m : 1;
    cloth->pos[node] = vec3_sub(outside, vec3_scale(slip, stopped));
}
#endif
