#include "view_layers.h"

/* out->scroll is in world cells. A layer scrolls by a fraction of its own cell, and a figure
 * cell is FINE_SCALE times smaller, so the figure layer needs FINE_SCALE times the fraction to
 * move the same pixels, and the hero's HERO_SCALE times. The sky is too far away to move at all. */
void view_out_push_layers(const ViewOut *out, ViewAtlases atlases, GlrFrame *out_frame) {
    Vec2 fine_scroll = vec2_scale(out->scroll, FINE_SCALE);
    glr_frame_push(out_frame, &out->world, atlases.world, out->scroll, false);
    glr_frame_push(out_frame, &out->fine, atlases.fine, fine_scroll, false);
    glr_frame_push(out_frame, &out->hero, atlases.hero, vec2_scale(out->hero_scroll, HERO_SCALE),
                   false);
    glr_frame_push(out_frame, &out->sky, atlases.world, (Vec2){ 0, 0 }, false);
    out_frame->layers[out_frame->count - 1].sky = true;
    out_frame->air = &out->air;
    out_frame->shadows = &out->shadows;
}
