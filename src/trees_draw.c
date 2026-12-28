#include "trees_draw.h"

#include <math.h>

#define TALLEST_M 16.0f
/* From above a whole trunk would reach over half the picture: it is drawn up to her shoulders. */
#define STUMP_M 1.5f

typedef void (*DrawTrunk)(const Tree *tree, const ViewFrame *frame, ViewOut *out);

static void draw_in_sight(const Trees *trees, WorldRect rect, DrawTrunk draw,
                          const ViewFrame *frame, ViewOut *out);
static void draw_from_above(const Tree *tree, const ViewFrame *frame, ViewOut *out);
static void draw_from_the_side(const Tree *tree, const ViewFrame *frame, ViewOut *out);
static FigureBox trunk_box(const Tree *tree, float height_m);

void trees_draw_topdown(const Trees *trees, const Terrain *terrain, const ViewFrame *frame,
                        ViewOut *out) {
    const HeightRange heights = view_heights_in_sight(terrain, frame, STUMP_M);
    const WorldRect rect = view_world_rect(frame, heights.lowest_m, heights.highest_m + STUMP_M);
    draw_in_sight(trees, rect, draw_from_above, frame, out);
}

void trees_draw_side(const Trees *trees, const Terrain *terrain, const ViewFrame *frame,
                     ViewOut *out) {
    const HeightRange heights = view_heights_in_sight(terrain, frame, TALLEST_M);
    const WorldRect rect = view_world_rect(frame, heights.lowest_m, heights.highest_m + TALLEST_M);
    draw_in_sight(trees, rect, draw_from_the_side, frame, out);
}

static void draw_in_sight(const Trees *trees, WorldRect rect, DrawTrunk draw,
                          const ViewFrame *frame, ViewOut *out) {
    const Vec2 middle = { 0.5f * (rect.x0 + rect.x1), 0.5f * (rect.y0 + rect.y1) };
    const float reach_m = 1 + 0.5f * fmaxf(rect.x1 - rect.x0, rect.y1 - rect.y0);
    const TreeSquares near = trees_squares(trees, middle, reach_m);
    for (int32_t y = near.y0; y <= near.y1 && near.x0 <= near.x1; y++) {
        const int32_t *first = &trees->first_in_square[y * trees->squares_x];
        for (int32_t i = first[near.x0]; i < first[near.x1 + 1]; i++) {
            const Tree *tree = &trees->items[i];
            if (!tree->is_felled && tree->foot.x > rect.x0 - 1 && tree->foot.x < rect.x1 + 1 &&
                tree->foot.y > rect.y0 - 1 && tree->foot.y < rect.y1 + 1) {
                draw(tree, frame, out);
            }
        }
    }
}

static void draw_from_above(const Tree *tree, const ViewFrame *frame, ViewOut *out) {
    draw_figure_box(&out->fine, frame, trunk_box(tree, STUMP_M));
}

static void draw_from_the_side(const Tree *tree, const ViewFrame *frame, ViewOut *out) {
    draw_figure_box_in_slab(&out->fine, frame, trunk_box(tree, tree->height_m));
}

static FigureBox trunk_box(const Tree *tree, float height_m) {
    return (FigureBox){ tree->foot, tree->trunk_m, height_m, 1, 0, FIGURE_WOOD };
}
