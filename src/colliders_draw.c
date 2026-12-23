#include "colliders_draw.h"

static void draw_from_above(const Shape *s, const Terrain *terrain, const ViewFrame *frame,
                            ViewOut *out);
static FigureBox prop_box(const Shape *s, const Terrain *terrain);

/* ponytail: looks at every collider there is; ask the search grid for those in the picture when
 * a scene has thousands and this shows in the bench */
void colliders_draw_topdown(const Colliders *c, const Terrain *terrain, const ViewFrame *frame,
                            ViewOut *out) {
    for (ColliderId id = 0; id < c->id_end; id++) {
        if (c->items[id].alive && c->items[id].is_prop) {
            draw_from_above(&c->items[id].shape, terrain, frame, out);
        }
    }
}

void colliders_draw_side(const Colliders *c, const Terrain *terrain, const ViewFrame *frame,
                         ViewOut *out) {
    for (ColliderId id = 0; id < c->id_end; id++) {
        if (c->items[id].alive && c->items[id].is_prop) {
            draw_figure_box_in_slab(&out->fine, frame, prop_box(&c->items[id].shape, terrain));
        }
    }
}

/* a wall is seen from above in its whole depth: its southern face, again and again to the north */
static void draw_from_above(const Shape *s, const Terrain *terrain, const ViewFrame *frame,
                            ViewOut *out) {
    FigureBox box = prop_box(s, terrain);
    const float north_m = s->at.y + s->half_m.y, row_m = 1 / (frame->rpm * FINE_SCALE);
    for (; box.feet.y <= north_m; box.feet.y += row_m) {
        draw_figure_box(&out->fine, frame, box);
    }
}

/* the part above the ground; for a wall, its southern face */
static FigureBox prop_box(const Shape *s, const Terrain *terrain) {
    float ground_m = terrain_height(terrain, s->at.x, s->at.y);
    float end_m = s->round_ends ? s->radius_m : 0;
    float foot_m = fmaxf(s->z0 - end_m, ground_m);
    return (FigureBox){ { s->at.x, s->at.y - s->half_m.y, foot_m },
                        s->half_m.x + s->radius_m,
                        s->z1 + end_m - foot_m,
                        1,
                        0,
                        FIGURE_WOOD };
}
