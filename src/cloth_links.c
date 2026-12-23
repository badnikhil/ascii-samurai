/* Builds the links of a cloth piece from its spread-out node positions. */
#include "cloth.h"

#include <math.h>

typedef struct {
    const ClothPiece *piece;
    const Vec3 *open;
    ClothLink *links;
    int32_t count;
} ClothNet;

typedef struct {
    int32_t col, row;
} GridPoint;

typedef struct {
    float shortest;
    float longest;
} LinkScale;

static void add_step_links(ClothNet *net, GridPoint step, LinkScale scale);
static void add_diagonals(ClothNet *net);
static int32_t across_cols(const ClothPiece *piece, int32_t span);
static void add_link(ClothNet *net, GridPoint from, GridPoint to, LinkScale scale);
static int32_t node_index(const ClothPiece *piece, GridPoint point);

int32_t cloth_links_of(const ClothPiece *piece, const Vec3 *open, ClothLink *links) {
    ClothNet net = { .piece = piece, .open = open, .links = links, .count = 0 };
    const LinkScale stiff_across = { piece->bend * piece->fold, INFINITY };
    add_step_links(&net, (GridPoint){ 1, 0 }, (LinkScale){ piece->fold, 1.0f });
    add_diagonals(&net);
    add_step_links(&net, (GridPoint){ 2, 0 }, stiff_across);
    add_step_links(&net, (GridPoint){ 0, 2 }, (LinkScale){ piece->bend, INFINITY });
    add_step_links(&net, (GridPoint){ 0, 1 }, (LinkScale){ 1.0f, 1.0f });
    return net.count;
}

static void add_step_links(ClothNet *net, GridPoint step, LinkScale scale) {
    const int32_t row_count = net->piece->rows - step.row;
    const int32_t col_count = across_cols(net->piece, step.col);
    for (int32_t row = 0; row < row_count; row++) {
        for (int32_t col = 0; col < col_count; col++) {
            const GridPoint from = { col, row };
            const GridPoint to = { col + step.col, row + step.row };
            add_link(net, from, to, scale);
        }
    }
}

static void add_diagonals(ClothNet *net) {
    const int32_t row_count = net->piece->rows - 1;
    const int32_t col_count = across_cols(net->piece, 1);
    const LinkScale scale = { 0.0f, 1.0f };
    for (int32_t row = 0; row < row_count; row++) {
        for (int32_t col = 0; col < col_count; col++) {
            add_link(net, (GridPoint){ col, row }, (GridPoint){ col + 1, row + 1 }, scale);
            add_link(net, (GridPoint){ col + 1, row }, (GridPoint){ col, row + 1 }, scale);
        }
    }
}

static int32_t across_cols(const ClothPiece *piece, int32_t span) {
    if (span == 0) {
        return piece->cols;
    }
    if (piece->closed) {
        /* too narrow to wrap without linking a node to itself */
        return piece->cols > span ? piece->cols : 0;
    }
    return piece->cols - span;
}

static void add_link(ClothNet *net, GridPoint from, GridPoint to, LinkScale scale) {
    if (from.row < net->piece->held_rows && to.row < net->piece->held_rows) {
        return;
    }
    const int32_t a = node_index(net->piece, from);
    const int32_t b = node_index(net->piece, to);
    const float length_m = vec3_len(vec3_sub(net->open[b], net->open[a]));
    const float shortest_m = scale.shortest * length_m;
    /* avoid 0 * INFINITY = NaN if two open nodes coincide */
    const float longest_m = isinf(scale.longest) ? INFINITY : scale.longest * length_m;
    net->links[net->count++] = (ClothLink){ (int16_t)a, (int16_t)b, shortest_m, longest_m };
}

static int32_t node_index(const ClothPiece *piece, GridPoint point) {
    const int32_t col = piece->closed ? point.col % piece->cols : point.col;
    return piece->first + col + point.row * piece->cols;
}
