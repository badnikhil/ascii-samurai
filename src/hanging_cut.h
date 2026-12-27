/* hanging_cut: a blade through cloth that hangs (hanging.h): each piece it goes through becomes two
 * pieces with an edge where the blade was; and cloth that gets shorter as it burns. For hanging.c
 * and hanging_burn.c. */
#ifndef HANGING_CUT_H
#define HANGING_CUT_H
#include "hanging.h"

/* Each step, sweep NULL when no blade is there. The blade needs some steps from one side of a
 * breadth to the other. When it has left one, that falls in two; threads it did not reach tear on
 * in the same line. */
void hanging_cut(HungCloth *hung, const CutSweep *sweep);

/* The same cloth, but its threads end where they do in `parts`, one for each piece: sooner than
 * now. Of what nothing holds a mere rag is nothing. */
void hanging_shorten(HungCloth *hung, const HungPart *parts);

/* Adds a piece of cloth, spread out; along: so many nodes on each thread. What is cut off a curtain
 * is held by nothing any more; both parts of a banner stay sewn to its pole. In hanging.c. */
void hanging_add_part(HungCloth *hung, const HungPart *part, int32_t along);

/* A thread is a column of nodes; the banner lies on its side, there it is a row. */
static inline bool hanging_lies_on_side(const HungCloth *hung) {
    return hung->what.kind == HANGING_BANNER;
}
static inline int32_t threads_of(const HungCloth *hung, const ClothPiece *piece) {
    return hanging_lies_on_side(hung) ? piece->rows : piece->cols;
}
static inline int32_t nodes_along(const HungCloth *hung, const ClothPiece *piece) {
    return hanging_lies_on_side(hung) ? piece->cols : piece->rows;
}
static inline int32_t node_on(const HungCloth *hung, const ClothPiece *piece, int32_t thread,
                              int32_t n) {
    return piece->first +
           (hanging_lies_on_side(hung) ? n + thread * piece->cols : thread + n * piece->cols);
}
#endif
